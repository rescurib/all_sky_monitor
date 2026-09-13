#include <opencv2/opencv.hpp>
#include <opencv2/aruco.hpp>
#if !(CV_VERSION_MAJOR > 4 || (CV_VERSION_MAJOR == 4 && CV_VERSION_MINOR >= 7))
#include <opencv2/aruco/charuco.hpp>
#endif
#include <iostream>
#include <iomanip>
#include <sstream>

#if defined(_WIN32)
#include <direct.h>
#include <windows.h>
#define MKDIR(path) _mkdir(path)
#else
#include <sys/stat.h>
#define MKDIR(path) mkdir(path, 0755)
#endif

using namespace cv;
using namespace std;

int main(int argc, char** argv)
{
#if defined(_WIN32)
    SetConsoleOutputCP(CP_UTF8);
#endif

    // ============ Parametros de Cámara =============//
    int device_id = 2; // Default 2 (cámara externa Logitech StreamCam)
    if (argc > 1) {
        device_id = std::atoi(argv[1]);
    }
    const int FRAME_WIDTH  = 540;  // Ancho del frame
    const int FRAME_HEIGHT = 405;  // 16:9 
    const int FPS = 30;            // Cuadros por segundo

    // ============ Parametros a fijar =============//
    #if defined(_WIN32)
    const double MANUAL_FOCUS    = 70.0;
    const double MANUAL_EXPOSURE = -6.0;  // DSHOW: log10(1/380) = -6.37
    #else
    const int MANUAL_FOCUS    = 70;
    const int MANUAL_EXPOSURE = 263;  // us
    #endif  

    const string OUTPUT_DIR = "calib_images"; // Carpeta de salida para las imágenes capturadas

    // Abrir cámara
#if defined(_WIN32)
    int backend = cv::CAP_DSHOW;
#else
    int backend = cv::CAP_V4L2;
#endif
    VideoCapture cap;
    if (!cap.open(device_id, backend)) {
        if (argc <= 1 && device_id != 0) {
            std::cout << "No se pudo abrir el dispositivo " << device_id << ", intentando con dispositivo 0..." << std::endl;
            device_id = 0;
            cap.open(device_id, backend);
        }
    }

    if (!cap.isOpened()) {
        cerr << "Error: No se pudo abrir la cámara (ID: " << device_id << ")." << endl;
        cerr << "Uso: " << argv[0] << " [ID_de_camara]" << endl;
        return -1;
    }
    cout << "Cámara abierta exitosamente en el dispositivo ID: " << device_id << endl;

    // Establecer parámetros de la cámara
    cap.set(CAP_PROP_FRAME_WIDTH, FRAME_WIDTH);
    cap.set(CAP_PROP_FRAME_HEIGHT, FRAME_HEIGHT);
    cap.set(CAP_PROP_FPS, FPS);
    #if defined(_WIN32)
    cap.set(CAP_PROP_FOCUS, 0); // Desactivar enfoque automático
    #else
    cap.set(CAP_PROP_AUTOFOCUS, 0); // Desactivar enfoque automático
    #endif
    cap.set(CAP_PROP_FOCUS, MANUAL_FOCUS);
    #if defined(_WIN32)
    cap.set(CAP_PROP_AUTO_EXPOSURE, 0.25); // CAP_DSHOW: 0.25 para desactivar la exposición automática en Windows
    #else
    cap.set(CAP_PROP_AUTO_EXPOSURE, 1); // CAP_V4L2: 1 para desactivar la exposición automática en Linux
    #endif  
    cap.set(CAP_PROP_EXPOSURE, MANUAL_EXPOSURE);

    // ============ Parametros del tablero ChArUco =============//
    const int squaresX = 6;
    const int squaresY = 8;
    const float squareLength = 0.02f;
    const float markerLength = 0.014f;

#if CV_VERSION_MAJOR > 4 || (CV_VERSION_MAJOR == 4 && CV_VERSION_MINOR >= 7)
    const auto dictionary = aruco::getPredefinedDictionary(aruco::DICT_5X5_100);
    const auto board = aruco::CharucoBoard(
        Size(squaresX, squaresY), squareLength, markerLength, dictionary);
    aruco::CharucoDetector detector(board);
#else
    Ptr<aruco::Dictionary> dictionary = aruco::getPredefinedDictionary(aruco::DICT_5X5_100);
    Ptr<aruco::CharucoBoard> board = aruco::CharucoBoard::create(
        squaresX, squaresY, squareLength, markerLength, dictionary);
#endif

    cout << "Tamaño del frame: " << FRAME_WIDTH << "x" << FRAME_HEIGHT << endl;
    cout << "FPS: " << FPS << endl;
    cout << "Enfoque manual: "    << (int)cap.get(CAP_PROP_FOCUS) << endl;
    cout << "Exposición manual: " << (int)cap.get(CAP_PROP_EXPOSURE) << endl;

    MKDIR(OUTPUT_DIR.c_str()); // Crear carpeta de salida si no existe

    cout << "Presiona 'ENTER' para capturar una imagen, 'q' o 'ESC' para salir." << endl;

    Mat frame;
    Mat display_frame;
    int saved_im_cnt = 0;

    while (true) {
        cap >> frame; // Capturar frame

        if (frame.empty()) {
            cerr << "Error: No se pudo capturar el frame." << endl;
            break;
        }

        frame.copyTo(display_frame);

        vector<Point2f> charuco_corners;
        vector<vector<Point2f>> marker_corners;
        vector<int> charuco_ids, marker_ids;

#if CV_VERSION_MAJOR > 4 || (CV_VERSION_MAJOR == 4 && CV_VERSION_MINOR >= 7)
        detector.detectBoard(frame, charuco_corners, charuco_ids,
                     marker_corners, marker_ids);
#else
        aruco::detectMarkers(frame, dictionary, marker_corners, marker_ids);
        if (!marker_ids.empty()) {
            aruco::interpolateCornersCharuco(marker_corners, marker_ids, frame, board, charuco_corners, charuco_ids);
        }
#endif

        if (!marker_ids.empty()) {
            aruco::drawDetectedMarkers(display_frame, marker_corners, marker_ids);
        }
        if (!charuco_corners.empty()) {
            aruco::drawDetectedCornersCharuco(
                display_frame, charuco_corners, charuco_ids, Scalar(0, 255, 255));
        }

        putText(display_frame, "Marcadores: " + to_string(marker_ids.size()),
            Point(20, 35), FONT_HERSHEY_SIMPLEX, 0.5, Scalar(0, 255, 0), 2);
        putText(display_frame, "Esquinas: " + to_string(charuco_ids.size()),
            Point(20, 50), FONT_HERSHEY_SIMPLEX, 0.5, Scalar(0, 255, 255), 2);

        imshow("Captura de Imagen", display_frame); // Mostrar detecciones en vivo

        char key = (char)waitKey(1);
        if (key == 27 || key == 'q') { // ESC o 'q' para salir
            break;
        } else if (key == 13) { // ENTER para capturar imagen
            stringstream ss;
            ss << OUTPUT_DIR << "/image_" << setw(3) << setfill('0') << saved_im_cnt++ << ".png";
            imwrite(ss.str(), frame);
            cout << "Imagen guardada: " << ss.str() << endl;
        }
    }

    cout << "Se capturaron " << saved_im_cnt << " imágenes." << endl;

    cap.release();
    destroyAllWindows();

    return 0;
}
