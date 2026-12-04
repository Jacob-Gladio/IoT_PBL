// Libraries
#include <Arduino.h>
#include <Adafruit_Sensor.h>    // Temp Sensor Library
#include <Adafruit_BMP280.h>    // Temp Sensor Library
#include <Adafruit_GFX.h>       // OLED Library
#include <Adafruit_SSD1306.h>   // OLED Library
#include <Wire.h>               // I2C Library
#include <SPI.h>                // SPI Library


// Global Variables
    // TEMPERATURE
Adafruit_BMP280 bmp;            // Temperature Pins
const int NUM_READINGS = 10;
float temp[NUM_READINGS];       // Initialize Temperature Array
float averageTemp = 0;          // Initialize Average Temperature

    // OLED DISPLAY
unsigned long lastOLEDTime = 0; // Time of Last OLED Update
#define SCREEN_WIDTH 128
#define SCREEN_HEIGHT 64
#define MOSI 23                 // Global MOSI
#define CLK 18                  // Global Clock
#define DC 16
#define OLED_CS 15              // Chip Select of OLED
#define RST 4
Adafruit_SSD1306 display(       // OLED Object
	SCREEN_WIDTH,
	SCREEN_HEIGHT,
	MOSI,
	CLK,
	DC,
	RST,
	OLED_CS
);

    // FAN CONTROL
#define POT_PIN 34              // Potentiometer Pin
#define FAN_PIN 14              // Fan Pin
int tempThresh = 0;             // Initialize Temperature Threshold
int pwmSpeed = 0;               // Initialize PWM Speed
const int PWM_FREQ = 5000;      // PWM Frequency (Hz)
const int PWM_RES = 8;          // PWM Resolution (8 bits: 0-255)

    // HELP BUTTON
#define HELP_BUTTON 25
volatile bool helpButtonFlag = false;
volatile unsigned long lastChangeHelp = 0;

    // BIT WISE
byte sysState = 0;
byte bitWise = 0;

    // ROOM STATE
bool roomOccupied = true;      // Initialize Room State

    // DAC
#define DAC_PIN 26

// Functions
    // BIT WISE
void systemState0On()           // Room State
{
    bitWise |= 0x01;            // Room Occupied 001
    sysState = bitWise & 0x07;  // Mask
}
void systemState1On()           // Temperature
{
    bitWise |= 0x02;            // Temperature too hot 010
    sysState = bitWise & 0x07;  // Mask
}
void systemState2On()           // Help Button
{
    bitWise |= 0x04;            // Help Button Pressed 100
    sysState = bitWise & 0x07;  // Mask
}

void systemState0Off()          // Help Button
{
    bitWise &= ~0x01;           // Help Button Pressed 100
    sysState = bitWise & 0x07;  // Mask
}
void systemState1Off()          // Help Button
{
    bitWise &= ~0x02;           // Help Button Pressed 100
    sysState = bitWise & 0x07;  // Mask
}
void systemState2Off()          // Help Button
{
    bitWise &= ~0x04;           // Help Button Pressed 100
    sysState = bitWise & 0x07;  // Mask
}
    // TEMPERATURE
float getAverage() {
    for (int t = 0; t < NUM_READINGS; t++)      // Store Last 10 Temperature Readings
    {
        temp[t] = bmp.readTemperature();
        delay(50);
    }
    float sum = 0;                               // Get Average Temperautre of Last 10 Temperature Readings
    for (int t = 0; t < NUM_READINGS; t++) 
    {
        sum = sum + temp[t];
    }
    return (float)sum / NUM_READINGS;
}

    // POTENTIOMETER THRESHOLD
float getTempThresh()
{
    int potVal = analogRead(POT_PIN);               // Reads Potentiometer Resistance
    tempThresh = map(potVal, 0, 255, 10, 40);      // Fan Will Only Turn On if Temperature >= 20
    return tempThresh;
}

    // FAN CONTROL
float fanControl()
{
    tempThresh = getTempThresh();                               // Get Temperature Threshold from Potentiometer
    averageTemp = getAverage();                                 // Get Average of Last 10 Temperature Readings
    if (averageTemp >= tempThresh && roomOccupied == true)
    {
        pwmSpeed = (int)((averageTemp - tempThresh) * (255) / (50.0 - tempThresh));
        pwmSpeed = constrain(pwmSpeed, 0, 255);                // Map Average Temperature to PWM Speed
    }
    else
    {
        pwmSpeed = 0;
    }
    return pwmSpeed;
}

    // HELP BUTTON
void IRAM_ATTR helpButton_ISR()
{
    if (millis() - lastChangeHelp > 200)
    {
        lastChangeHelp = millis();
        helpButtonFlag = true;
    }
}
void onHelpButtonPressed()
{
    systemState2On();
    Serial.println("Help Button Pressed!");
}

void setup() {
// Initialize Components
    Serial.begin(115200);   // Initialize Serial Monitor

    // TEMPERATURE
    Wire.begin();           // Initialize I2C
    if(!bmp.begin(0x76))    // Initialize BMP280 Sensor
    { 
    Serial.println("BMP280 Not Found"); 
    while(true); 
    }
    Serial.println("BMP280 Found");

    // OLED DISPLAY
    display.begin(SSD1306_SWITCHCAPVCC);    // Initialize OLED
    display.clearDisplay();                 // Clear Display
    display.setTextSize(1);                 // Set Text Size
    display.setTextColor(SSD1306_WHITE);    // Set Text Color
    display.setCursor(0, 0);                // Set Cursor Position
    display.display();                      // Update Display

    // POTENTIOMETER ADC
    analogReadResolution(8);               // Set Analog 8 Bit Resolution
    analogSetAttenuation(ADC_11db);         // Measure 0-3.3V Range
    pinMode(POT_PIN, INPUT);

    // FAN CONTROL
    ledcAttach(FAN_PIN, PWM_FREQ, PWM_RES);   // Attach PWM Channel to Fan Pin

    // HELP BUTTON
    pinMode(HELP_BUTTON, INPUT_PULLUP);
    attachInterrupt(digitalPinToInterrupt(HELP_BUTTON), helpButton_ISR, FALLING);

}

void loop() {
// OLED DISPLAY
if (millis() - lastOLEDTime >= 2000)    // Update OLED Display Every 2 Seconds
{
    lastOLEDTime = millis();

    // TEMPERATURE
    averageTemp = getAverage();       // Get Average of Last 10 Temperature Readings
    Serial.print("averageTemp: ");
    Serial.println(averageTemp);
    Serial.print("tempThresh: ");
    Serial.println(tempThresh);
    Serial.print("potVal: ");
    Serial.println(analogRead(POT_PIN));
    Serial.print("pwmSpeed: ");
    Serial.println(pwmSpeed);

    // Display Average Temperature & Room State on OLED Display
    display.clearDisplay();                 // Clear Display
    display.setCursor(0, 0);                // Set Cursor Position
    display.print("Temp: ");                // Display Text
    display.print(averageTemp);             // Display Average Temperature
    display.println(" C");                  // Display Text
    display.print("Room Occupied: ");
    display.println(roomOccupied);
    display.display();                      // Update Display

    // BIT WISE
    Serial.print("Status Bits: ");
    Serial.println(sysState, BIN);

    systemState2Off();          // Bit for Help Button
}

// FAN CONTROL
pwmSpeed = fanControl();        // Get PWM Speed from Fan Control Function
ledcWrite(FAN_PIN, pwmSpeed);
dacWrite(26, pwmSpeed);         // Uses DAC to output pwmSpeed as a voltage

// HELP BUTTON
if (helpButtonFlag == true)
{
  helpButtonFlag = false;
  onHelpButtonPressed();
}

}