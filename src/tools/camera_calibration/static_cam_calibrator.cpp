/**
 * @file static_cam_calibrator.cpp
 * @brief Herramienta de calibración de cámara utilizando imágenes estáticas y tableros ChArUco.
 * @details Carga imágenes guardadas desde un directorio (ej. CalibData), detecta patrones ChArUco,
 * realiza la calibración intrínseca de la cámara y guarda el modelo en JSON y Markdown.
 */

#include <iostream>
#include <vector>
#include <string>
#include <chrono>
#include <iomanip>
#include <sstream>
#include <fstream>
#include <clocale>
#include <filesystem>
#include <algorithm>
#include <optional>

#ifdef _WIN32
#include <windows.h>
#endif

#include <opencv2/opencv.hpp>
#include <opencv2/objdetect.hpp>
#include <opencv2/calib3d.hpp>
#include <opencv2/aruco.hpp>
#if !(CV_VERSION_MAJOR > 4 || (CV_VERSION_MAJOR == 4 && CV_VERSION_MINOR >= 7))
#include <opencv2/aruco/charuco.hpp>
#else
#include <opencv2/aruco/aruco_calib.hpp>
#endif

#include <opencv2/core/utils/logger.hpp>

#include "argparse.hpp"
#include "json.hpp"

using json = nlohmann::json;
namespace fs = std::filesystem;

#if CV_VERSION_MAJOR > 4 || (CV_VERSION_MAJOR == 4 && CV_VERSION_MINOR >= 7)
using DictionaryType = cv::aruco::Dictionary;
#else
using DictionaryType = cv::Ptr<cv::aruco::Dictionary>;
#endif

// Función para obtener diccionario ArUco predefinido por nombre
DictionaryType GetPredefinedDictionaryByName(const std::string& name) {
  if (name == "DICT_4X4_50") return cv::aruco::getPredefinedDictionary(cv::aruco::DICT_4X4_50);
  if (name == "DICT_4X4_100") return cv::aruco::getPredefinedDictionary(cv::aruco::DICT_4X4_100);
  if (name == "DICT_4X4_250") return cv::aruco::getPredefinedDictionary(cv::aruco::DICT_4X4_250);
  if (name == "DICT_4X4_1000") return cv::aruco::getPredefinedDictionary(cv::aruco::DICT_4X4_1000);
  if (name == "DICT_5X5_50") return cv::aruco::getPredefinedDictionary(cv::aruco::DICT_5X5_50);
  if (name == "DICT_5X5_100") return cv::aruco::getPredefinedDictionary(cv::aruco::DICT_5X5_100);
  if (name == "DICT_5X5_250") return cv::aruco::getPredefinedDictionary(cv::aruco::DICT_5X5_250);
  if (name == "DICT_5X5_1000") return cv::aruco::getPredefinedDictionary(cv::aruco::DICT_5X5_1000);
  if (name == "DICT_6X6_50") return cv::aruco::getPredefinedDictionary(cv::aruco::DICT_6X6_50);
  if (name == "DICT_6X6_100") return cv::aruco::getPredefinedDictionary(cv::aruco::DICT_6X6_100);
  if (name == "DICT_6X6_250") return cv::aruco::getPredefinedDictionary(cv::aruco::DICT_6X6_250);
  if (name == "DICT_6X6_1000") return cv::aruco::getPredefinedDictionary(cv::aruco::DICT_6X6_1000);
  if (name == "DICT_7X7_50") return cv::aruco::getPredefinedDictionary(cv::aruco::DICT_7X7_50);
  if (name == "DICT_7X7_100") return cv::aruco::getPredefinedDictionary(cv::aruco::DICT_7X7_100);
  if (name == "DICT_7X7_250") return cv::aruco::getPredefinedDictionary(cv::aruco::DICT_7X7_250);
  if (name == "DICT_7X7_1000") return cv::aruco::getPredefinedDictionary(cv::aruco::DICT_7X7_1000);
  if (name == "DICT_ARUCO_ORIGINAL") return cv::aruco::getPredefinedDictionary(cv::aruco::DICT_ARUCO_ORIGINAL);
  
  std::cerr << "Advertencia: Diccionario '" << name << "' no reconocido. Usando DICT_5X5_100 por defecto." << std::endl;
  return cv::aruco::getPredefinedDictionary(cv::aruco::DICT_5X5_100);
}

// Obtiene la fecha y hora actual en formato ISO8601
std::string GetCurrentISO8601Time() {
  auto now = std::chrono::system_clock::now();
  auto in_time_t = std::chrono::system_clock::to_time_t(now);
  std::stringstream ss;
#ifdef _WIN32
  struct tm buf;
  if (localtime_s(&buf, &in_time_t) == 0) {
    ss << std::put_time(&buf, "%Y-%m-%dT%H:%M:%S");
  } else {
    ss << "unknown";
  }
#else
  struct tm buf;
  if (localtime_r(&in_time_t, &buf) != nullptr) {
    ss << std::put_time(&buf, "%Y-%m-%dT%H:%M:%S");
  } else {
    ss << "unknown";
  }
#endif
  return ss.str();
}

int main(int argc, char* argv[]) {
#ifdef _WIN32
  SetConsoleOutputCP(CP_UTF8);
  SetConsoleCP(CP_UTF8);
#endif
  std::setlocale(LC_ALL, "");

  argparse::ArgumentParser program("static_cam_calibrator", "1.1.0");
  program.add_description("Calibrador de cámara CLI utilizando imágenes estáticas de un directorio y tableros ChArUco.");

  program.add_argument("-p", "--dir", "--input-dir")
         .help("Directorio que contiene las imágenes de calibración (default: calib_images)")
         .default_value(std::string("calib_images"));

  program.add_argument("-c", "--cols")
         .help("Número de columnas del tablero ChArUco (cuadrados negros/blancos en X) (default: 8)")
         .scan<'i', int>()
         .default_value(8);

  program.add_argument("-r", "--rows")
         .help("Número de filas del tablero ChArUco (cuadrados negros/blancos en Y) (default: 11)")
         .scan<'i', int>()
         .default_value(11);

  program.add_argument("-s", "--square-size")
         .help("Tamaño del lado de un cuadrado en metros (default: 0.030)")
         .scan<'g', double>()
         .default_value(0.030);

  program.add_argument("-m", "--marker-size")
         .help("Tamaño del lado del marcador ArUco en metros (default: 0.015)")
         .scan<'g', double>()
         .default_value(0.015);

  program.add_argument("-f", "--dict")
         .help("Nombre del diccionario ArUco (ej: DICT_5X5_100, DICT_4X4_50, DICT_6X6_250) (default: DICT_5X5_100)")
         .default_value(std::string("DICT_5X5_100"));

  program.add_argument("-o", "--output")
         .help("Nombre base para los archivos de salida del modelo (default: camera_model)")
         .default_value(std::string("camera_model"));

  program.add_argument("--show")
         .help("Mostrar vista previa de las imágenes procesadas en una ventana de OpenCV")
         .default_value(false)
         .implicit_value(true);

  program.add_argument("--min-corners")
         .help("Número mínimo de esquinas ChArUco detectadas para considerar válida una imagen (default: 4)")
         .scan<'i', int>()
         .default_value(4);

  try {
    program.parse_args(argc, argv);
  } catch (const std::runtime_error& err) {
    std::cerr << "Error de argumentos: " << err.what() << std::endl;
    std::cerr << program;
    return 1;
  }

  std::string input_dir = program.get<std::string>("--dir");
  int cols = program.get<int>("--cols");
  int rows = program.get<int>("--rows");
  double square_size = program.get<double>("--square-size");
  double marker_size = program.get<double>("--marker-size");
  std::string dict_name = program.get<std::string>("--dict");
  std::string output_base = program.get<std::string>("--output");
  bool show_preview = program.get<bool>("--show");
  int min_corners = program.get<int>("--min-corners");

  if (!fs::exists(input_dir) || !fs::is_directory(input_dir)) {
    std::cerr << "Error: El directorio de entrada '" << input_dir << "' no existe o no es un directorio válido." << std::endl;
    return 1;
  }

  // Recolectar rutas de imágenes soportadas
  std::vector<fs::path> image_paths;
  for (const auto& entry : fs::directory_iterator(input_dir)) {
    if (entry.is_regular_file()) {
      std::string ext = entry.path().extension().string();
      std::transform(ext.begin(), ext.end(), ext.begin(), [](unsigned char c) { return std::tolower(c); });
      if (ext == ".jpg" || ext == ".jpeg" || ext == ".png" || ext == ".bmp" || ext == ".tif" || ext == ".tiff" || ext == ".webp") {
        image_paths.push_back(entry.path());
      }
    }
  }

  // Ordenar alfabéticamente para procesamiento consistente
  std::sort(image_paths.begin(), image_paths.end());

  if (image_paths.empty()) {
    std::cerr << "Error: No se encontraron imágenes válidas en el directorio '" << input_dir << "'." << std::endl;
    return 1;
  }

  std::cout << "Iniciando calibrador con imágenes estáticas:" << std::endl;
  std::cout << "  - Directorio de imágenes: " << input_dir << std::endl;
  std::cout << "  - Total de imágenes encontradas: " << image_paths.size() << std::endl;
  std::cout << "  - Configuración Tablero: " << cols << "x" << rows << std::endl;
  std::cout << "  - Diccionario ArUco: " << dict_name << std::endl;
  std::cout << "  - Tamaño cuadrado: " << square_size << " m / Tamaño marcador: " << marker_size << " m" << std::endl;
  std::cout << "  - Mínimo de esquinas requeridas: " << min_corners << std::endl;
  std::cout << "  - Salida base: " << output_base << std::endl;

  // Configurar tablero ChArUco y detector
  auto dictionary = GetPredefinedDictionaryByName(dict_name);
#if CV_VERSION_MAJOR > 4 || (CV_VERSION_MAJOR == 4 && CV_VERSION_MINOR >= 7)
  cv::Ptr<cv::aruco::CharucoBoard> board = cv::makePtr<cv::aruco::CharucoBoard>(
      cv::Size(cols, rows), static_cast<float>(square_size), static_cast<float>(marker_size), dictionary);

  // Parámetros optimizados para imágenes de alta resolución (ej. cámaras de teléfonos móviles)
  cv::aruco::CharucoParameters charucoParams;
  cv::aruco::DetectorParameters detectorParams = cv::aruco::DetectorParameters();
  detectorParams.adaptiveThreshWinSizeMin = 3;
  detectorParams.adaptiveThreshWinSizeMax = 83; // Ventana ampliada para detectar marcadores grandes en fotos de alta resolución
  detectorParams.adaptiveThreshWinSizeStep = 10;

  cv::aruco::CharucoDetector detector(*board, charucoParams, detectorParams);
#else
  cv::Ptr<cv::aruco::CharucoBoard> board = cv::aruco::CharucoBoard::create(
      cols, rows, static_cast<float>(square_size), static_cast<float>(marker_size), dictionary);

  cv::Ptr<cv::aruco::DetectorParameters> detectorParams = cv::aruco::DetectorParameters::create();
  detectorParams->adaptiveThreshWinSizeMin = 3;
  detectorParams->adaptiveThreshWinSizeMax = 83;
  detectorParams->adaptiveThreshWinSizeStep = 10;
#endif

  // Vectores para almacenar detecciones de calibración
  std::vector<std::vector<cv::Point2f>> all_charuco_corners;
  std::vector<std::vector<int>> all_charuco_ids;
  cv::Size image_size(0, 0);

  int processed_count = 0;
  int valid_count = 0;
  int total_raw_markers_found = 0;

  std::cout << "\nProcesando imágenes..." << std::endl;

  for (size_t i = 0; i < image_paths.size(); ++i) {
    const auto& img_path = image_paths[i];
    cv::Mat frame = cv::imread(img_path.string());
    if (frame.empty()) {
      std::cerr << "[" << (i + 1) << "/" << image_paths.size() << "] Error al leer imagen: " << img_path.filename().string() << std::endl;
      continue;
    }

    if (image_size.width == 0 && image_size.height == 0) {
      image_size = frame.size();
      std::cout << "Resolución detectada de las imágenes: " << image_size.width << "x" << image_size.height << std::endl;
    } else if (frame.size() != image_size) {
      std::cout << "[" << (i + 1) << "/" << image_paths.size() << "] " << img_path.filename().string()
                << " - Advertencia: tamaño de imagen (" << frame.cols << "x" << frame.rows 
                << ") difiere de " << image_size.width << "x" << image_size.height << ". Omitiendo." << std::endl;
      continue;
    }

    processed_count++;
    std::vector<cv::Point2f> charuco_corners;
    std::vector<int> charuco_ids;
    std::vector<std::vector<cv::Point2f>> marker_corners;
    std::vector<int> marker_ids;

    // Detectar marcadores ArUco y esquinas ChArUco
#if CV_VERSION_MAJOR > 4 || (CV_VERSION_MAJOR == 4 && CV_VERSION_MINOR >= 7)
    detector.detectBoard(frame, charuco_corners, charuco_ids, marker_corners, marker_ids);
#else
    cv::aruco::detectMarkers(frame, dictionary, marker_corners, marker_ids, detectorParams);
    if (!marker_ids.empty()) {
      cv::aruco::interpolateCornersCharuco(marker_corners, marker_ids, frame, board, charuco_corners, charuco_ids);
    }
#endif

    total_raw_markers_found += marker_ids.size();

    if (static_cast<int>(charuco_ids.size()) >= min_corners) {
      all_charuco_corners.push_back(charuco_corners);
      all_charuco_ids.push_back(charuco_ids);
      valid_count++;
      std::cout << "[" << (i + 1) << "/" << image_paths.size() << "] " << img_path.filename().string()
                << " -> OK (" << charuco_ids.size() << " esquinas ChArUco, " 
                << marker_ids.size() << " marcadores ArUco)" << std::endl;
    } else {
      std::cout << "[" << (i + 1) << "/" << image_paths.size() << "] " << img_path.filename().string()
                << " -> OMITIDA (esquinas ChArUco: " << charuco_ids.size() 
                << ", marcadores ArUco detectados: " << marker_ids.size() << ")" << std::endl;
    }

    if (show_preview) {
      cv::Mat display_frame;
      frame.copyTo(display_frame);
      if (!charuco_ids.empty()) {
        cv::aruco::drawDetectedCornersCharuco(display_frame, charuco_corners, charuco_ids);
      } else if (!marker_ids.empty()) {
        cv::aruco::drawDetectedMarkers(display_frame, marker_corners, marker_ids);
      }
      std::stringstream ss;
      ss << img_path.filename().string() << " (" << charuco_ids.size() << " esquinas ChArUco, " << marker_ids.size() << " ArUco)";
      cv::putText(display_frame, ss.str(), cv::Point(20, 40),
                  cv::FONT_HERSHEY_SIMPLEX, 0.7, cv::Scalar(0, 255, 0), 2);
      cv::imshow("Calibrador Móvil", display_frame);
      int key = cv::waitKey(100);
      if (key == 27) {
        std::cout << "\n[!] Proceso interrumpido por el usuario." << std::endl;
        cv::destroyAllWindows();
        return 0;
      }
    }
  }

  if (show_preview) {
    cv::destroyAllWindows();
  }

  if (all_charuco_corners.size() < 3) {
    std::cerr << "\n[ERROR] Se recopilaron muy pocas imágenes válidas (" << all_charuco_corners.size() 
              << "). Se necesitan al menos 3 para calibrar." << std::endl;
    
    std::cerr << "\n--- DIAGNÓSTICO DE DETECCIÓN ---" << std::endl;
    if (total_raw_markers_found == 0) {
      std::cerr << "-> No se detectó NINGÚN marcador ArUco en ninguna foto." << std::endl;
      std::cerr << "   Causa probable: Diccionario ArUco incorrecto (probó con '--dict " << dict_name << "')." << std::endl;
      std::cerr << "   Sugerencia: Verifique qué diccionario se usó para imprimir el tablero (ej. DICT_5X5_100, DICT_4X4_50, etc.)." << std::endl;
    } else {
      std::cerr << "-> Se detectaron marcadores ArUco (" << total_raw_markers_found << " en total), pero NO coinciden con las dimensiones del tablero (" << cols << "x" << rows << ")." << std::endl;
      std::cerr << "   Causa probable: Las dimensiones de columnas/filas (-c / -r) o tamaño de cuadrado/marcador (-s / -m) no coinciden con el tablero físico." << std::endl;
      std::cerr << "   Sugerencia: Si su tablero es de 8x6, ejecute: ./mobile_cam_calibrator -c 8 -r 6 -s 0.020 -m 0.014" << std::endl;
      std::cerr << "               Si su tablero es de 6x8, ejecute: ./mobile_cam_calibrator -c 6 -r 8 -s 0.020 -m 0.014" << std::endl;
    }
    return 1;
  }

  std::cout << "\nCalculando calibración de cámara con " << valid_count << " imágenes válidas de " 
            << processed_count << " procesadas. Por favor espere..." << std::endl;

  cv::Mat camera_matrix = cv::Mat::eye(3, 3, CV_64F);
  cv::Mat dist_coeffs = cv::Mat::zeros(8, 1, CV_64F);
  std::vector<cv::Mat> rvecs, tvecs;

  // Realizar la calibración usando esquinas interpoladas de ChArUco
  double reproj_error = cv::aruco::calibrateCameraCharuco(
      all_charuco_corners,
      all_charuco_ids,
      board,
      image_size,
      camera_matrix,
      dist_coeffs,
      rvecs,
      tvecs,
      cv::CALIB_FIX_K3
  );

  std::cout << "Calibración finalizada con éxito." << std::endl;
  std::cout << "  - Error de reproyección: " << reproj_error << " px" << std::endl;

  // Obtener fecha de calibración
  std::string calib_date = GetCurrentISO8601Time();

  // Guardar en formato JSON
  std::string json_filename = output_base + ".json";
  std::ofstream json_file(json_filename);
  if (json_file.is_open()) {
    json j;
    j["fecha_calibracion"] = calib_date;
    j["directorio_imagenes"] = input_dir;
    j["diccionario_aruco"] = dict_name;
    j["configuracion_tablero"] = { {"columnas", cols}, {"filas", rows}, {"tamano_cuadrado_m", square_size}, {"tamano_marcador_m", marker_size} };
    j["imagenes_totales"] = processed_count;
    j["imagenes_usadas"] = valid_count;
    j["resolucion"] = { {"ancho", image_size.width}, {"alto", image_size.height} };
    j["error_reproyeccion"] = reproj_error;
    
    j["matriz_camara"] = json::array();
    for (int i = 0; i < 3; ++i) {
      json row = json::array();
      for (int j_idx = 0; j_idx < 3; ++j_idx) {
        row.push_back(camera_matrix.at<double>(i, j_idx));
      }
      j["matriz_camara"].push_back(row);
    }

    j["coeficientes_distorsion"] = json::array();
    for (int i = 0; i < dist_coeffs.rows * dist_coeffs.cols; ++i) {
      j["coeficientes_distorsion"].push_back(dist_coeffs.at<double>(i));
    }

    json_file << j.dump(4);
    json_file.close();
    std::cout << "  - Modelo guardado en: " << json_filename << std::endl;
  } else {
    std::cerr << "Error: No se pudo escribir en el archivo JSON: " << json_filename << std::endl;
  }

  // Guardar en formato Markdown
  std::string md_filename = output_base + ".md";
  std::ofstream md_file(md_filename);
  if (md_file.is_open()) {
    md_file << "# Modelo de Calibración de Cámara (Imágenes Estáticas / Móvil)\n\n";
    md_file << "- **Fecha de Calibración:** " << calib_date << "\n";
    md_file << "- **Directorio de Origen:** `" << input_dir << "`\n";
    md_file << "- **Configuración del Tablero:** " << cols << "x" << rows << " (cuadrado: " << square_size << " m, marcador: " << marker_size << " m, dicc: " << dict_name << ")\n";
    md_file << "- **Imágenes Procesadas / Válidas:** " << processed_count << " / " << valid_count << "\n";
    md_file << "- **Resolución de Imagen:** " << image_size.width << "x" << image_size.height << "\n";
    md_file << "- **Error de Reproyección:** " << std::fixed << std::setprecision(5) << reproj_error << " px\n\n";
    
    md_file << "## Matriz de la Cámara (K)\n";
    md_file << "| | | |\n";
    md_file << "|---|---|---|\n";
    for (int i = 0; i < 3; ++i) {
      md_file << "| " << std::fixed << std::setprecision(6) 
              << camera_matrix.at<double>(i, 0) << " | "
              << camera_matrix.at<double>(i, 1) << " | "
              << camera_matrix.at<double>(i, 2) << " |\n";
    }
    md_file << "\n";

    md_file << "## Coeficientes de Distorsión\n";
    int dist_count = dist_coeffs.rows * dist_coeffs.cols;
    if (dist_count >= 5) {
      md_file << "- **k1:** " << dist_coeffs.at<double>(0) << "\n";
      md_file << "- **k2:** " << dist_coeffs.at<double>(1) << "\n";
      md_file << "- **p1:** " << dist_coeffs.at<double>(2) << "\n";
      md_file << "- **p2:** " << dist_coeffs.at<double>(3) << "\n";
      md_file << "- **k3:** " << dist_coeffs.at<double>(4) << "\n";
    }
    for (int i = 5; i < dist_count; ++i) {
      md_file << "- **k" << (i - 1) << ":** " << dist_coeffs.at<double>(i) << "\n";
    }

    md_file.close();
    std::cout << "  - Modelo guardado en: " << md_filename << std::endl;
  } else {
    std::cerr << "Error: No se pudo escribir en el archivo Markdown: " << md_filename << std::endl;
  }

  std::cout << "\nCalibración finalizada." << std::endl;
  return 0;
}
