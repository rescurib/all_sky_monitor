/**
 * @file cam_recorder_imx477.cpp
 * @brief Grabador de video por línea de comandos para la cámara IMX477 en una
 *        Raspberry Pi Zero 2W.
 * @details En Raspberry Pi OS la IMX477 se maneja con libcamera, por lo que
 * OpenCV no puede leerla directamente con V4L2: los cuadros se obtienen con una
 * tubería de GStreamer (libcamerasrc -> appsink).
 */

#include <chrono>
#include <clocale>
#include <csignal>
#include <cstdlib>
#include <filesystem>
#include <initializer_list>
#include <iomanip>
#include <iostream>
#include <memory>
#include <sstream>
#include <stdexcept>
#include <string>
#include <system_error>

#include <opencv2/core.hpp>
#include <opencv2/videoio.hpp>
#include <opencv2/videoio/registry.hpp>

#include "argparse.hpp"
#include "indicators.hpp"

namespace cam_recorder {

namespace {

constexpr char kProgramName[] = "cam_recorder_imx477";
constexpr char kVersion[] = "1.0.0";

// Resolución máxima que admite el codificador H.264 de la Pi Zero 2W.
constexpr int kMaxHardwareWidth = 1920;
constexpr int kMaxHardwareHeight = 1080;

// Señal recibida (0 mientras no se pida interrumpir la grabación).
volatile std::sig_atomic_t g_signal = 0;

// Solo anota la señal para que el bucle cierre bien el archivo. Se restaura el
// comportamiento por defecto para que un segundo Ctrl+C fuerce la salida.
void HandleSignal(int signal) {
  g_signal = signal;
  std::signal(signal, SIG_DFL);
}

// Comprueba que GStreamer tenga instalados todos los elementos indicados.
// Se hace antes de abrir una tubería porque, si falta alguno, OpenCV puede
// quedarse bloqueado en lugar de devolver un error.
bool HasElements(std::initializer_list<const char*> elements) {
  for (const std::string element : elements) {
    const std::string command = "gst-inspect-1.0 --exists " + element;
    if (std::system(command.c_str()) != 0) {
      std::cerr << "Error: falta el elemento de GStreamer '" << element
                << "' (o la herramienta gst-inspect-1.0).\n"
                << "Revisa las dependencias en el README." << std::endl;
      return false;
    }
  }
  return true;
}

}  // namespace

/** @brief Parámetros de una grabación. */
struct RecordConfig {
  int width;
  int height;
  int fps;
  int duration_seconds;
  int bitrate_kbps;
  bool hardware_encoder;
  std::string output_file;
};

/**
 * @brief Construye la tubería de GStreamer que entrega cuadros BGR a OpenCV.
 * @details `drop=true` descarta cuadros viejos si el programa no da abasto, para
 * no agotar la memoria (la Pi Zero 2W solo tiene 512 MB).
 */
std::string BuildCapturePipeline(const RecordConfig& config) {
  std::ostringstream pipeline;
  pipeline << "libcamerasrc ! "
           << "video/x-raw,format=NV12,width=" << config.width
           << ",height=" << config.height << ",framerate=" << config.fps
           << "/1 ! "
           << "videoconvert ! video/x-raw,format=BGR ! "
           << "appsink drop=true max-buffers=2 sync=false";
  return pipeline.str();
}

/**
 * @brief Construye la tubería que codifica en H.264 por hardware y guarda MP4.
 */
std::string BuildWriterPipeline(const RecordConfig& config) {
  std::ostringstream pipeline;
  pipeline << "appsrc ! videoconvert ! video/x-raw,format=I420 ! "
           << "v4l2h264enc extra-controls=\"controls,video_bitrate="
           << config.bitrate_kbps * 1000 << "\" ! "
           << "video/x-h264,level=(string)4 ! h264parse ! mp4mux ! "
           << "filesink location=\"" << config.output_file << "\"";
  return pipeline.str();
}

/**
 * @brief Interfaz base de los comandos de la aplicación (patrón Command).
 */
class Command {
 public:
  virtual ~Command() = default;

  /**
   * @brief Ejecuta la acción del comando.
   * @return Código de salida (0 si todo salió bien).
   */
  virtual int Execute() = 0;
};

/** @brief Lista las cámaras que detecta libcamera. */
class ListCommand : public Command {
 public:
  int Execute() override {
    // rpicam-hello es el nombre actual; libcamera-hello, el de versiones
    // anteriores de Raspberry Pi OS.
    const int status = std::system(
        "if command -v rpicam-hello >/dev/null; "
        "then rpicam-hello --list-cameras; "
        "else libcamera-hello --list-cameras; fi");
    if (status != 0) {
      std::cerr << "Error: no se pudo listar las cámaras. Instala rpicam-apps."
                << std::endl;
      return 1;
    }
    return 0;
  }
};

/** @brief Graba video de la IMX477 durante un tiempo determinado. */
class RecordCommand : public Command {
 public:
  explicit RecordCommand(const RecordConfig& config) : config_(config) {}

  int Execute() override {
    if (!cv::videoio_registry::hasBackend(cv::CAP_GSTREAMER)) {
      std::cerr << "Error: esta instalación de OpenCV no tiene soporte para "
                   "GStreamer."
                << std::endl;
      return 1;
    }
    if (!HasElements({"libcamerasrc", "videoconvert", "appsink"}) ||
        (config_.hardware_encoder &&
         !HasElements({"appsrc", "v4l2h264enc", "h264parse", "mp4mux"}))) {
      return 1;
    }

    cv::VideoCapture capture(BuildCapturePipeline(config_), cv::CAP_GSTREAMER);
    cv::Mat frame;
    // Leer un primer cuadro confirma que la cámara realmente está entregando
    // imagen antes de crear el archivo de salida.
    if (!capture.isOpened() || !capture.read(frame)) {
      std::cerr << "Error: no se pudo obtener imagen de la cámara.\n"
                << "Verifica con --list que se detecte la IMX477 y que esté "
                   "instalado gstreamer1.0-libcamera."
                << std::endl;
      return 1;
    }

    cv::VideoWriter writer;
    if (!OpenWriter(writer, frame.size())) {
      std::cerr << "Error: no se pudo crear el archivo '" << config_.output_file
                << "' con el codificador seleccionado." << std::endl;
      return 1;
    }

    PrintConfig(frame.size());

    std::signal(SIGINT, HandleSignal);
    std::signal(SIGTERM, HandleSignal);

    const Result result = Record(capture, writer, frame);

    // release() envía el fin de flujo; sin él el MP4 queda ilegible.
    writer.release();
    capture.release();

    return Report(result);
  }

 private:
  struct Result {
    long long frames = 0;
    double seconds = 0.0;
    bool capture_failed = false;
  };

  bool OpenWriter(cv::VideoWriter& writer, const cv::Size& size) const {
    if (config_.hardware_encoder) {
      return writer.open(BuildWriterPipeline(config_), cv::CAP_GSTREAMER, 0,
                         config_.fps, size, true);
    }
    return writer.open(config_.output_file,
                       cv::VideoWriter::fourcc('m', 'p', '4', 'v'),
                       config_.fps, size, true);
  }

  void PrintConfig(const cv::Size& size) const {
    std::cout << "Configuración de grabación:\n"
              << "  - Resolución: " << size.width << "x" << size.height << "\n"
              << "  - FPS: " << config_.fps << "\n"
              << "  - Codificador: "
              << (config_.hardware_encoder ? "H.264 por hardware"
                                           : "MPEG-4 por software")
              << "\n"
              << "  - Duración: " << config_.duration_seconds << " s\n"
              << "  - Archivo de salida: " << config_.output_file << "\n"
              << std::endl;
  }

  // Escribe cuadros hasta cumplir la duración, recibir una señal o perder la
  // cámara. `frame` llega con el primer cuadro ya leído.
  Result Record(cv::VideoCapture& capture, cv::VideoWriter& writer,
                cv::Mat& frame) const {
    using Clock = std::chrono::steady_clock;
    using indicators::option::BarWidth;
    using indicators::option::PostfixText;

    indicators::ProgressBar bar{
        BarWidth{20},
        indicators::option::Start{"["},
        indicators::option::Fill{"█"},
        indicators::option::Lead{""},
        indicators::option::Remainder{"░"},
        indicators::option::End{"]"},
        indicators::option::ForegroundColor{indicators::Color::blue},
        indicators::option::ShowPercentage{true}};
    indicators::show_console_cursor(false);

    Result result;
    const auto start = Clock::now();
    auto next_update = start;
    const double total = config_.duration_seconds;

    while (g_signal == 0) {
      writer.write(frame);
      ++result.frames;

      const auto now = Clock::now();
      result.seconds = std::chrono::duration<double>(now - start).count();
      if (result.seconds >= total) {
        break;
      }

      // Redibujar solo unas pocas veces por segundo para ahorrar CPU.
      if (now >= next_update) {
        next_update = now + std::chrono::milliseconds(250);

        const size_t columns = indicators::terminal_width();
        bar.set_option(BarWidth{columns > 60 ? columns - 50 : 10});

        std::ostringstream text;
        text << std::fixed << std::setprecision(1) << " " << result.seconds
             << " s / " << config_.duration_seconds << " s";
        bar.set_option(PostfixText{text.str()});
        bar.set_progress(static_cast<size_t>(result.seconds / total * 100.0));
      }

      if (!capture.read(frame)) {
        result.capture_failed = g_signal == 0;
        break;
      }
    }

    if (g_signal == 0 && !result.capture_failed) {
      bar.set_progress(100);
    }
    indicators::show_console_cursor(true);
    std::cout << std::endl;
    return result;
  }

  int Report(const Result& result) const {
    std::error_code error;
    const auto bytes = std::filesystem::file_size(config_.output_file, error);
    if (error || bytes == 0) {
      std::cerr << "Error: el archivo de salida está vacío. Revisa el "
                   "codificador (--encoder)."
                << std::endl;
      return 1;
    }

    if (result.capture_failed) {
      std::cerr << "Error: se interrumpió la captura de video." << std::endl;
    } else if (g_signal != 0) {
      std::cout << "[!] Grabación interrumpida por el usuario." << std::endl;
    }

    std::cout << "  - Fotogramas escritos: " << result.frames << "\n"
              << "  - Archivo guardado: " << config_.output_file << std::endl;

    // El video se reproduce a los FPS nominales: si se capturaron menos, se
    // verá acelerado.
    if (result.seconds > 1.0) {
      const double real_fps = result.frames / result.seconds;
      if (real_fps < config_.fps * 0.9) {
        std::cout << "Aviso: solo se lograron " << std::fixed
                  << std::setprecision(1) << real_fps << " de " << config_.fps
                  << " FPS. Reduce la resolución o los FPS." << std::endl;
      }
    }

    if (result.capture_failed) {
      return 1;
    }
    // Convención de Unix para procesos terminados por una señal.
    return g_signal == 0 ? 0 : 128 + g_signal;
  }

  RecordConfig config_;
};

namespace {

/** @brief Declara las opciones de la línea de comandos y el texto de ayuda. */
void DefineArguments(argparse::ArgumentParser& program) {
  program.add_description(
      "Graba video de una cámara IMX477 en una Raspberry Pi Zero 2W.");

  // La ayuda se define aquí (y no la de argparse) para mostrarla en español.
  program.add_argument("-h", "--help")
      .help("Muestra esta ayuda y termina")
      .flag();
  program.add_argument("-v", "--version")
      .help("Muestra la versión y termina")
      .flag();
  program.add_argument("-l", "--list")
      .help("Lista las cámaras detectadas por libcamera y termina")
      .flag();

  program.add_argument("-t", "--duration")
      .help("Duración de la grabación en segundos")
      .metavar("SEG")
      .scan<'i', int>()
      .default_value(10);
  program.add_argument("-o", "--output")
      .help("Archivo de video de salida (.mp4)")
      .metavar("ARCHIVO")
      .default_value(std::string("out.mp4"));
  program.add_argument("-W", "--width")
      .help("Ancho de la imagen en píxeles")
      .metavar("PX")
      .scan<'i', int>()
      .default_value(1280);
  program.add_argument("-H", "--height")
      .help("Alto de la imagen en píxeles")
      .metavar("PX")
      .scan<'i', int>()
      .default_value(720);
  program.add_argument("-f", "--fps")
      .help("Fotogramas por segundo")
      .metavar("FPS")
      .scan<'i', int>()
      .default_value(30);
  program.add_argument("-e", "--encoder")
      .help("Codificador: hw (H.264 por hardware) o sw (MPEG-4 por software)")
      .metavar("TIPO")
      .default_value(std::string("hw"));
  program.add_argument("-b", "--bitrate")
      .help("Tasa de bits en kbps (solo con --encoder hw)")
      .metavar("KBPS")
      .scan<'i', int>()
      .default_value(8000);

  program.add_epilog(
      "Ejemplos:\n"
      "  cam_recorder_imx477 --list\n"
      "  cam_recorder_imx477 -t 60 -o noche.mp4\n"
      "  cam_recorder_imx477 -W 1920 -H 1080 -f 15 -b 10000");
}

/**
 * @brief Lee y valida las opciones de grabación.
 * @throws std::invalid_argument si algún valor no es admisible.
 */
RecordConfig ReadConfig(const argparse::ArgumentParser& program) {
  const std::string encoder = program.get<std::string>("--encoder");
  if (encoder != "hw" && encoder != "sw") {
    throw std::invalid_argument("--encoder debe ser 'hw' o 'sw'");
  }

  RecordConfig config;
  config.width = program.get<int>("--width");
  config.height = program.get<int>("--height");
  config.fps = program.get<int>("--fps");
  config.duration_seconds = program.get<int>("--duration");
  config.bitrate_kbps = program.get<int>("--bitrate");
  config.hardware_encoder = encoder == "hw";
  config.output_file = program.get<std::string>("--output");

  if (config.width <= 0 || config.height <= 0 || config.width % 2 != 0 ||
      config.height % 2 != 0) {
    throw std::invalid_argument(
        "el ancho y el alto deben ser números pares positivos");
  }
  if (config.fps <= 0 || config.duration_seconds <= 0) {
    throw std::invalid_argument("los FPS y la duración deben ser positivos");
  }
  if (config.bitrate_kbps <= 0 || config.bitrate_kbps > 100000) {
    throw std::invalid_argument("--bitrate debe estar entre 1 y 100000 kbps");
  }
  if (config.hardware_encoder && (config.width > kMaxHardwareWidth ||
                                  config.height > kMaxHardwareHeight)) {
    throw std::invalid_argument(
        "el codificador por hardware admite como máximo 1920x1080");
  }
  // Las comillas romperían la tubería de GStreamer.
  if (config.output_file.empty() ||
      config.output_file.find_first_of("\"\\") != std::string::npos) {
    throw std::invalid_argument("nombre de archivo de salida no válido");
  }
  return config;
}

}  // namespace
}  // namespace cam_recorder

int main(int argc, char* argv[]) {
  std::setlocale(LC_CTYPE, "");

  argparse::ArgumentParser program(cam_recorder::kProgramName,
                                   cam_recorder::kVersion,
                                   argparse::default_arguments::none);
  cam_recorder::DefineArguments(program);

  std::unique_ptr<cam_recorder::Command> command;
  try {
    program.parse_args(argc, argv);

    if (program.get<bool>("--help")) {
      std::cout << program;
      return 0;
    }
    if (program.get<bool>("--version")) {
      std::cout << cam_recorder::kVersion << std::endl;
      return 0;
    }

    if (program.get<bool>("--list")) {
      command = std::make_unique<cam_recorder::ListCommand>();
    } else {
      command = std::make_unique<cam_recorder::RecordCommand>(
          cam_recorder::ReadConfig(program));
    }
  } catch (const std::exception& error) {
    std::cerr << "Error en los argumentos: " << error.what() << "\n"
              << "Usa --help para ver las opciones disponibles." << std::endl;
    return 1;
  }

  return command->Execute();
}
