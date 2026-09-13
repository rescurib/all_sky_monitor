#include <opencv2/opencv.hpp>
#include <opencv2/aruco.hpp>
#include <iostream>
#include <iomanip>
#include <sstream>

#if defined(_WIN32)
#include <direct.h>
#include <windows.h>
#endif

using namespace cv;
using namespace std;

int main(int argc, char** argv)
{
#if defined(_WIN32)
    SetConsoleOutputCP(CP_UTF8);
#endif

   // ============ Parametros de Cámara =============//
    const int CAMERA_ID    = 1;    // 0: Predeterminado, 1: Cámara externa
    const int FRAME_WIDTH  = 540;  // Ancho del frame
    const int FRAME_HEIGHT = 405;  // 16:9 
    const int FPS = 30;            // Cuadros por segundo

    // ============ Parametros a fijar =============//
    const double MANUAL_FOCUS    = 70.0;
    const double MANUAL_EXPOSURE = -6.0;

    const string OUTPUT_DIR = "calib_images"; // Carpeta de salida para las imágenes capturadas

    // Abrir cámara
    VideoCapture cap(CAMERA_ID);

    if (!cap.isOpened()) {
        cerr << "Error: No se pudo abrir la cámara." << endl;
        return -1;
    }

    // Establecer parámetros de la cámara
    cap.set(CAP_PROP_FRAME_WIDTH, FRAME_WIDTH);
    cap.set(CAP_PROP_FRAME_HEIGHT, FRAME_HEIGHT);
    cap.set(CAP_PROP_FPS, FPS);
    cap.set(CAP_PROP_FOCUS, 0); // Desactivar enfoque automático
    cap.set(CAP_PROP_FOCUS, MANUAL_FOCUS);
    #if defined(_WIN32)
    cap.set(CAP_PROP_AUTO_EXPOSURE, 0.25); // CAP_DSHOW: 0.25 para desactivar la exposición automática en Windows
    #else
    cap.set(CAP_PROP_AUTO_EXPOSURE, 0); // CAP_V4L2: 0 para desactivar la exposición automática en Linux
    #endif  
    cap.set(CAP_PROP_EXPOSURE, MANUAL_EXPOSURE);

    // ============ Parametros del tablero ChArUco =============//
    const int squaresX = 6;
    const int squaresY = 8;
    const float squareLength = 0.02f;
    const float markerLength = 0.014f;
    const auto dictionary = aruco::getPredefinedDictionary(aruco::DICT_5X5_100);
    const auto board = aruco::CharucoBoard(
        Size(squaresX, squaresY), squareLength, markerLength, dictionary);
    aruco::CharucoDetector detector(board);

    cout << "Tamaño del frame: " << FRAME_WIDTH << "x" << FRAME_HEIGHT << endl;
    cout << "FPS: " << FPS << endl;
    cout << "Enfoque manual: "    << (int)cap.get(CAP_PROP_FOCUS) << endl;
    cout << "Exposición manual: " << (int)cap.get(CAP_PROP_EXPOSURE) << endl;

    _mkdir(OUTPUT_DIR.c_str()); // Crear carpeta de salida si no existe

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
        detector.detectBoard(frame, charuco_corners, charuco_ids,
                     marker_corners, marker_ids);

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
