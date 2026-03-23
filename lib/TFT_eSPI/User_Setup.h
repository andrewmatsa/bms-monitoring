// User_Setup.h для ESP32 S3 Super Mini
// Піни: SCL=2, SDA=4, CS=5, DC=12, RST=13

#define USER_SETUP_LOADED

// Driver
#define ST7789_DRIVER

// ESP32 S3
#define ESP32_S3

// Display resolution
#define TFT_WIDTH  240
#define TFT_HEIGHT 280

// Піни для ESP32 S3
#define TFT_CS   5   // Chip Select
#define TFT_DC   12  // Data/Command
#define TFT_RST  13  // Reset
#define TFT_MOSI 4   // MOSI (SDA)
#define TFT_SCLK 2   // SCLK (SCL)

// SPI
#define TFT_SPI_FREQUENCY  27000000
#define TFT_SPI_READ_FREQUENCY  20000000
#define TFT_SPI_FREQUENCY_DIV 2

// Rotation
#define TFT_ROTATION 2

// Colors
#define TFT_BLACK       0x0000
#define TFT_NAVY        0x000F
#define TFT_DARKGREEN   0x03E0
#define TFT_DARKCYAN    0x03EF
#define TFT_MAROON      0x7800
#define TFT_PURPLE      0x780F
#define TFT_OLIVE       0x7BE0
#define TFT_LIGHTGREY   0xC618
#define TFT_DARKGREY    0x7BEF
#define TFT_BLUE        0x001F
#define TFT_GREEN       0x07E0
#define TFT_CYAN        0x07FF
#define TFT_RED         0xF800
#define TFT_MAGENTA     0xF81F
#define TFT_YELLOW      0xFFE0
#define TFT_WHITE       0xFFFF
#define TFT_ORANGE      0xFDA0
#define TFT_GREENYELLOW 0xB7E0
#define TFT_PINK        0xFC9F

