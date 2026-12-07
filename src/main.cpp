// every library we need
#include <Arduino.h>
#include <SPI.h>                // SPI Library
#include <MFRC522.h>
#include <SD.h>
#include <Wire.h>               // I2C Library
#include <Adafruit_Sensor.h>    // Temp Sensor Library
#include <Adafruit_BMP280.h>    // Temp Sensor Library
#include <Adafruit_GFX.h>       // OLED Library
#include <Adafruit_SSD1306.h>   // OLED Library
#include <WiFi.h>
#include <WebServer.h>
#include <ArduinoJson.h>

// GLOBAL VARIABLES --------------------------------------------------------------------------------------------------------------

// define the pins for the RFID reader
#define RFID_SS 5
#define RFID_RST 17

// define LED pins
#define LED_RED 27
#define LED_GREEN 32

//define the pin for the SD card reader
#define SDchipSelect 2
File dataFile; // create a file object to hold the data [1]

// The time variable is used to store the time when the last RFID card was read
unsigned long indicatorStart = 0; // the time the program started
unsigned long indicatorTime = 0; // how long i want it to wait/ stay at that state
bool indicatorOn = false; // states if the program is running

// helps the program remember the last card that was read, so it doesn't keep reading the same card over and over again and changing states (occupied/free)
String lastUID = ""; // the last UID that was read
unsigned long lastScanTime = 0; // the time when the last UID was read  

// CHANGED: Replaced hardcoded array with dynamic authorization
String authorizedUID = "";        // Holds the UID of the current occupant (empty if free)
bool systemInitialized = false;   // false = Room FREE (Up for grabs) true = Room OCCUPIED (Locked to authorizedUID)

bool roomOccupied = false; // the state of the room if it is occupied or not
String roomStatus;

// creating the object from the library to act as the reader [2]
MFRC522 rfid(RFID_SS, RFID_RST); // remember rfid is the object name we're calling back


// WiFi AP [3]
const char* ssid = "Eyanat_Jacob_PBL";
const char* password = "6767sigma";

// WebPage
WebServer server(80); // creates the webserver that can be accessed through the IP

    // TEMPERATURE [4]
Adafruit_BMP280 bmp;            // Temperature Pins
const int NUM_READINGS = 10;
float temp[NUM_READINGS];       // Initialize Temperature Array
float averageTemp = 0;          // Initialize Average Temperature

    // OLED DISPLAY [4]
unsigned long lastOLEDTime = 0; // Time of Last OLED Update
#define SCREEN_WIDTH 128
#define SCREEN_HEIGHT 64
#define DC 16
#define OLED_CS 15              // Chip Select of OLED
#define RST 4
Adafruit_SSD1306 display(       // OLED Object
	SCREEN_WIDTH,
	SCREEN_HEIGHT,
	&SPI, // [5]
	DC,
	RST,
	OLED_CS
);

    // FAN CONTROL [6]
#define POT_PIN 34              // Potentiometer Pin
#define FAN_PIN 14              // Fan Pin
int tempThresh = 0;             // Initialize Temperature Threshold
int pwmSpeed = 0;               // Initialize PWM Speed
const int PWM_FREQ = 5000;      // PWM Frequency (Hz)
const int PWM_RES = 8;          // PWM Resolution (8 bits: 0-255)

    // HELP BUTTON [7]
#define HELP_BUTTON 25
volatile bool helpButtonFlag = false;
volatile unsigned long lastChangeHelp = 0;

    // BIT WISE [8]
byte sysState = 0;
byte bitWise = 0;

    // DAC [6]
#define DAC_PIN 26

// FUNCTIONS -----------------------------------------------------------------------------------------------------------------------------
    // BIT WISE [8]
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

String getUID() { // [2]
  String uid = ""; // create a string to store the UID
  for (byte i = 0; i < rfid.uid.size; i++) { // loop through the UID bytes (normally 4 according to Lab 9)
    if(rfid.uid.uidByte[i] < 0x10) {
      uid += "0"; // add a leading zero for single-digit hex values --> 1 = 01, 2 = 02, etc
    }
    uid = uid + String(rfid.uid.uidByte[i], HEX); // Turns the byte into hex text
    if (i < rfid.uid.size - 1) { // Add a space after each byte except the last
      uid = uid + " "; 
    }
  }
  uid.toUpperCase(); // convert the string to uppercase
  return uid; // return the UID string
}

// CHANGED: Check against single dynamic variable instead of array [2]
bool isAuthorized(String uid) { // receives the card text, and returns with true or false if it respects the parameters
  if (!systemInitialized) return false; // Room is free, nobody authorized yet
  return (uid == authorizedUID); // Only the current holder is authorized
}

void startIndicatorTimer(unsigned long duration) { // [2]
  indicatorStart = millis(); // store the current time/ calling back the global variable with the proper functions
  indicatorTime = duration; // store the duration
  indicatorOn = true; // set the indicator to on
}

void redOFF() {
  digitalWrite(LED_RED, LOW);
}

// CHANGED: Added "Release Logic" in the Checkout(final else) [1,2]
void onAccessGranted(){
  Serial.println("Access granted");
  indicatorOn = false;
  redOFF();

  roomOccupied = !roomOccupied; // toggle the state of the room

  if(roomOccupied == true){ // if the room is occupied, it will check in the user
    digitalWrite(LED_GREEN, HIGH);
    Serial.println("Room: OCCUPIED");
    dataFile = SD.open("/checkins.csv", FILE_APPEND); // makes that the data is added one after the other line by line
    if (dataFile) {
      dataFile.print(millis() / 1000); // tells the time in seconds since the program started
      dataFile.print(","); //tells the code to go to the next column
      dataFile.println("Check-in");
      dataFile.close(); // saves
    }
    systemState0On();
  } else {
    digitalWrite(LED_GREEN, LOW);
    Serial.println("Room: FREE");
    dataFile = SD.open("/checkins.csv", FILE_APPEND);
    if (dataFile) {
      dataFile.print(millis() / 1000);
      dataFile.print(",");
      dataFile.println("Check-out");
      dataFile.close(); // saves
    }
    systemState0Off();

    //"UP FOR GRABS" ADDED HERE
    systemInitialized = false; // Unlock the room
    authorizedUID = "";        // Clear the previous user
    Serial.println("Room released. Up for grabs");
  }
}

void onAccessDenied(){  // [2]
  Serial.println("Access denied");
  startIndicatorTimer(1000); // start the timer for 1 second
  digitalWrite(LED_RED, HIGH); // turn on the red LED
}

void onTimerExpired(){  // [2]
  redOFF();
  indicatorOn = false;
  Serial.println( "READY");
}

// CHANGED  // [1,2]
void onCardScanned(String uid){
  if(uid == lastUID && millis() - lastScanTime < 2000) { // if the same card is scanned within 2 seconds, ignore it
    Serial.println("Card already scanned, please wait...");
    return;
  }
  lastUID = uid; // update the last scanned UID
  lastScanTime = millis(); // update the last scan time

  Serial.print("Card UID: ");
  Serial.println(uid);

  // SCENARIO 1: ROOM IS FREE -> ANY card claims it
  if (!systemInitialized) {
    authorizedUID = uid;       // This card becomes the authorized one
    systemInitialized = true;  // Lock the room to this card
    roomOccupied = true;       // Force occupied state
    
    digitalWrite(LED_GREEN, HIGH);
    digitalWrite(LED_RED, LOW);
    Serial.print("Room CLAIMED by: ");
    Serial.println(authorizedUID);
    Serial.println("Room: OCCUPIED");
    
    dataFile = SD.open("/checkins.csv", FILE_APPEND);
    if (dataFile) {
      dataFile.print(millis() / 1000);
      dataFile.print(",");
      dataFile.println("Check-in");
      dataFile.close();
    }
    systemState0On();
    return; // Exit immediately, do not run toggle logic below
  }

  // SCENARIO 2: ROOM IS OCCUPIED -> Only authorized card toggles [2]
  if(isAuthorized(uid) == true){
    onAccessGranted();
  }
  else{
    onAccessDenied();
  }
}


void handleRoot(){ // [9]
  JsonDocument data; // creates a JSON document to hold the data
  data["Room Status"] = roomStatus; // adds the room status to the JSON document
  data["Average Temperature"] = averageTemp;
  data["Authorized UID"] = authorizedUID;
  data["Fan Status"] = pwmSpeed;
  data["Status Byte"] = sysState;

  String output;
  serializeJson(data, output); // serializes the JSON document to a string
  serializeJson(data, Serial); // makes the "data" readable in the serial monitor
  server.send(200, "application/json", output); // sends the JSON document to the web server
}

    // TEMPERATURE [9]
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

  // POTENTIOMETER THRESHOLD [6]
float getTempThresh()
{
    int potVal = analogRead(POT_PIN);               // Reads Potentiometer Resistance
    tempThresh = map(potVal, 0, 255, 10, 40);      // Fan Will Only Turn On if Temperature >= 20
    return tempThresh;
}

  // FAN CONTROL [10]
float fanControl()
{
    tempThresh = getTempThresh();                               // Get Temperature Threshold from Potentiometer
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

    // HELP BUTTON [7]
void IRAM_ATTR helpButton_ISR()
{
    if (millis() - lastChangeHelp > 200)
    {
        lastChangeHelp = millis();
        helpButtonFlag = true;
    }
}
void onHelpButtonPressed()  // [7]
{
    systemState2On();
    Serial.println("Help Button Pressed!");
    dataFile = SD.open("/checkins.csv", FILE_APPEND);
    if (dataFile) {
      dataFile.print(millis() / 1000);
      dataFile.print(",");
      dataFile.println("Help request");
      dataFile.close(); // saves
    }
}


void setup() {

  Serial.begin(115200); // start the serial communication
  pinMode(RFID_SS, OUTPUT);
  digitalWrite(RFID_SS, HIGH);
  pinMode(SDchipSelect, OUTPUT);
  digitalWrite(SDchipSelect, HIGH);
  pinMode(OLED_CS, OUTPUT);
  digitalWrite(OLED_CS, HIGH);

  SPI.begin();            // start the SPI bus

    // TEMPERATURE
  Wire.begin();           // Initialize I2C
  if(!bmp.begin(0x76))    // Initialize BMP280 Sensor [4]
  { 
  Serial.println("BMP280 Not Found"); 
  while(true); 
  }
  Serial.println("BMP280 Found");

   // OLED DISPLAY [4]
  display.begin(SSD1306_SWITCHCAPVCC);    // Initialize OLED
  display.clearDisplay();                 // Clear Display
  display.setTextSize(1);                 // Set Text Size
  display.setTextColor(SSD1306_WHITE);    // Set Text Color
  display.setCursor(0, 0);                // Set Cursor Position
  display.display();                      // Update Display

  // POTENTIOMETER ADC [6]
  analogReadResolution(8);               // Set Analog 8 Bit Resolution
  analogSetAttenuation(ADC_11db);         // Measure 0-3.3V Range
  pinMode(POT_PIN, INPUT);

  // FAN CONTROL [11]
  ledcAttach(FAN_PIN, PWM_FREQ, PWM_RES);   // Attach PWM Channel to Fan Pin

  // HELP BUTTON [7]
  pinMode(HELP_BUTTON, INPUT_PULLUP);
  attachInterrupt(digitalPinToInterrupt(HELP_BUTTON), helpButton_ISR, FALLING);


  pinMode(LED_RED, OUTPUT); // set the LED pins as output
  pinMode(LED_GREEN, OUTPUT);
  
  digitalWrite(LED_RED, LOW); // turn off the LEDs starting state
  digitalWrite(LED_GREEN, LOW);

  rfid.PCD_Init(); // initialize the RFID reader [2]

  Serial.println("Initializing SD card...");
  if (SD.begin(SDchipSelect)){ // [1]
    Serial.println("SD card Found");
    if (!SD.exists("/checkins.csv")) {
      dataFile = SD.open("/checkins.csv", FILE_WRITE); // This creates the file in esp32's format [1]
      if (dataFile) { // [1]
        dataFile.println("Time,Event"); // write the header to the file
        dataFile.close(); // close the file to save the changes
      }
    }
  } else {
    Serial.println("SD card not found");
  }

  Serial.println("tap a card...");
  Serial.println(" Room: FREE");

  WiFi.softAP(ssid,password); // start the WiFi access point [3]
  Serial.print("Access Point: ");
  Serial.println(WiFi.softAPIP());

  server.on("/data", handleRoot); // when /data is accessed, call the handleRoot function [3]
  server.begin();
  Serial.println("Web server Started");
}

void loop() {
  if (rfid.PICC_IsNewCardPresent() && rfid.PICC_ReadCardSerial()) { // [2]
    String uid = getUID();
    onCardScanned(uid);
    rfid.PICC_HaltA();
    rfid.PCD_StopCrypto1();
  }

   // Timer
  if (indicatorOn == true){ // [2]
    unsigned long elapsed = millis() - indicatorStart; 

    if (elapsed >= indicatorTime){
      onTimerExpired();
    }
    else if ((elapsed / 200) % 2 == 0){
      digitalWrite(LED_RED, HIGH);
    }
    else{
      digitalWrite(LED_RED, LOW);
    }
  }
    // Refresh Webpage [3]
  server.handleClient();

    // ROOM STATUS
  if (roomOccupied == true)
  {
    roomStatus = "OCCUPIED";
  }
  else
  {
    roomStatus = "FREE";
  }

    // OLED DISPLAY [4,9]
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

    if (averageTemp > 30)
    {
      systemState1On();
      Serial.println("ROOM IS TOO HOT!");
    }
    else
    {
      systemState1Off();
    }

    // Display Average Temperature & Room State on OLED Display
    display.clearDisplay();                 // Clear Display
    display.setCursor(0, 0);                // Set Cursor Position
    display.print("Temp: ");                // Display Text
    display.print(averageTemp);             // Display Average Temperature
    display.println(" C");                  // Display Text
    display.print("Room Occupied: ");
    display.println(roomStatus);
    display.display();                      // Update Display

    // DAC [6]
    Serial.print("pwmSpeed Expected Voltage: ");
    Serial.println(pwmSpeed / 255.0 * 3.3);

    // BIT WISE
    Serial.print("Status Bits: ");
    Serial.println(sysState, BIN);

    systemState2Off();          // Bit for Help Button
  }

    // FAN CONTROL [6,11]
  pwmSpeed = fanControl();        // Get PWM Speed from Fan Control Function
  ledcWrite(FAN_PIN, pwmSpeed);
  dacWrite(DAC_PIN, pwmSpeed);         // Uses DAC to output pwmSpeed as a voltage
    // HELP BUTTON [7]
  if (helpButtonFlag == true)
  {
    helpButtonFlag = false;
    onHelpButtonPressed();
  }
}

// SOURCES
  // [1]  D. Saju, "Lab 5", 243-3E5-DW Internet of Things I, Dawson College, Fall 2026
  // [2]  D. Saju, "Lab 9", 243-3E5-DW Internet of Things I, Dawson College, Fall 2026
  // [3]  D. Saju, "Lab 7", 243-3E5-DW Internet of Things I, Dawson College, Fall 2026
  // [4]  D. Saju, "Lab 6", 243-3E5-DW Internet of Things I, Dawson College, Fall 2026
  // [5]  
  // [6]  D. Saju, "Lab 12", 243-3E5-DW Internet of Things I, Dawson College, Fall 2026
  // [7]  D. Saju, "Lab 10", 243-3E5-DW Internet of Things I, Dawson College, Fall 2026
  // [8]  D. Saju, "Lab 2", 243-3E5-DW Internet of Things I, Dawson College, Fall 2026
  // [9]  D. Saju, "Lab 11", 243-3E5-DW Internet of Things I, Dawson College, Fall 2026
  // [10] 
  // [11] Arduino Forum, “'ledcSetup' was not declared in this scope”, Online. Available: https://forum.arduino.cc/t/ledcsetup-was-not-declared-in-this-scope/1347125. Accessed: Wednesday, December 2nd, 2026.