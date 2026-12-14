# Grabador para la cámara IMX477 (Raspberry Pi Zero 2W)
PROJECT_NAME = cam_recorder_imx477
SRC = $(PROJECT_NAME).cpp
TARGET = $(PROJECT_NAME)

CXX = g++
CXXFLAGS = -std=c++17 -O2 -Wall $(shell pkg-config --cflags opencv4) -I../../common/inc
LDFLAGS = $(shell pkg-config --libs opencv4)

all: $(TARGET)

$(TARGET): $(SRC)
	$(CXX) $(CXXFLAGS) -o $@ $^ $(LDFLAGS)

clean:
	rm -f $(TARGET)

.PHONY: all clean
