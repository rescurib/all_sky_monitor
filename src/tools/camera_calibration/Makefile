# Proyectos
TARGETS = cam_calibrator static_cam_calibrator charuco_detection calib_from_files capture_calib_images

# Detectar OpenCV usando pkg-config
OPENCV_CFLAGS = $(shell pkg-config --cflags opencv4 2>/dev/null)
OPENCV_LIBS   = $(shell pkg-config --libs opencv4 2>/dev/null)

# Compilador y flags
CXX = g++
CXXFLAGS = -std=c++17 $(OPENCV_CFLAGS) -I../../common/inc
LDFLAGS = $(OPENCV_LIBS)

all: $(TARGETS)

cam_calibrator: cam_calibrator.cpp
	$(CXX) $(CXXFLAGS) -o $@ $^ $(LDFLAGS)

static_cam_calibrator: static_cam_calibrator.cpp
	$(CXX) $(CXXFLAGS) -o $@ $^ $(LDFLAGS)

charuco_detection: charuco_detection.cpp
	$(CXX) $(CXXFLAGS) -o $@ $^ $(LDFLAGS)

calib_from_files: calib_from_files.cpp
	$(CXX) $(CXXFLAGS) -o $@ $^ $(LDFLAGS)

capture_calib_images: capture_calib_images.cpp
	$(CXX) $(CXXFLAGS) -o $@ $^ $(LDFLAGS)

clean:
	rm -f $(TARGETS) cam_calibrator.exe static_cam_calibrator.exe charuco_detection.exe calib_from_files.exe

