// every library we need
#include <Arduino.h>
#include <SPI.h>
#include <MFRC522.h>
#include <SD.h>
#include <Wire.h>
#include <Adafruit_Sensor.h>
#include <Adafruit_BMP280.h>
#include <WiFi.h>
#include <WebServer.h>
#include <ArduinoJson.h>

// GLOBAL VARIABLES --------------------------------------------------------------------------------------------------------------

// define the pins for the RFID reader
#define RFID_SS 5
#define RFID_RST 17

// define LED pins
#define LED_RED 26
#define LED_GREEN 25

//define the pin for the SD card reader
#define SDchipSelect 2
File dataFile; // create a file object to hold the data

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
bool buttonPressed = false;

// creating the object from the library to act as the reader
MFRC522 rfid(RFID_SS, RFID_RST); // remember rfid is the object name we're calling back


// WiFi AP
const char* ssid = "Eyanat_Jacob_PBL";
const char* password = "6767sigma";

// WebPage
WebServer server(80); // creates the webserver that can be accessed through the IP

// BMP280 sensor
Adafruit_BMP280 bmp;
 

// FUNCTIONS -----------------------------------------------------------------------------------------------------------------------------
String getUID() {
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

// CHANGED: Check against single dynamic variable instead of array
bool isAuthorized(String uid) { // receives the card text, and returns with true or false if it respects the parameters
  if (!systemInitialized) return false; // Room is free, nobody authorized yet
  return (uid == authorizedUID); // Only the current holder is authorized
}

void startIndicatorTimer(unsigned long duration) {
  indicatorStart = millis(); // store the current time/ calling back the global variable with the proper functions
  indicatorTime = duration; // store the duration
  indicatorOn = true; // set the indicator to on
}

void redOFF() {
  digitalWrite(LED_RED, LOW);
}

// CHANGED: Added "Release Logic" in the Checkout(final else)
void onAccessGranted(){
  Serial.println("Access granted");
  indicatorOn = false;
  redOFF();

  roomOccupied = !roomOccupied; // toggle the state of the room

  if(roomOccupied == true && buttonPressed == false){ // if the room is occupied and the button is not pressed, it will check in the user
    digitalWrite(LED_GREEN, HIGH);
    Serial.println("Room: OCCUPIED");
    dataFile = SD.open("/checkins.csv", FILE_APPEND); // makes that the data is added one after the other line by line
    dataFile.print(millis() / 1000); // tells the time in seconds since the program started
    dataFile.print(","); //tells the code to go to the next column
    dataFile.println("Check-in");
    dataFile.close(); // saves
  } else if(roomOccupied == true && buttonPressed == true){ // if the room is occupied and the button is pressed, it will check out the user
    digitalWrite(LED_GREEN, HIGH);
    Serial.println("Room: OCCUPIED, HELP NEEDED");
    dataFile = SD.open("/checkins.csv", FILE_APPEND);
    dataFile.print(millis() / 1000);
    dataFile.print(",");
    dataFile.println("Help request");
    dataFile.close(); // saves 
    buttonPressed = false;
  }else{
    digitalWrite(LED_GREEN, LOW);
    Serial.println("Room: FREE");
    dataFile = SD.open("/checkins.csv", FILE_APPEND);
    dataFile.print(millis() / 1000);
    dataFile.print(",");
    dataFile.println("Check-out");
    dataFile.close(); // saves

    //"UP FOR GRABS" ADDED HERE
    systemInitialized = false; // Unlock the room
    authorizedUID = "";        // Clear the previous user
    Serial.println("Room released. Up for grabs");
  }
}

void onAccessDenied(){
  Serial.println("Access denied");
  startIndicatorTimer(1000); // start the timer for 1 second
}

void onTimerExpired(){
  redOFF();
  indicatorOn = false;
  Serial.println( "READY");
}

// CHANGED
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
    dataFile.print(millis() / 1000);
    dataFile.print(",");
    dataFile.println("Check-in");
    dataFile.close();
    return; // Exit immediately, do not run toggle logic below
  }

  // SCENARIO 2: ROOM IS OCCUPIED -> Only authorized card toggles
  if(isAuthorized(uid) == true){
    onAccessGranted();
  }
  else{
    onAccessDenied();
  }
}

 // void handleDataPage() {
  // Calls the placeholder functions (will return live data once teammate code is added)
  float avgTemp = getAverageTemperature();
  int fanLvl = getFanLevel();
  uint8_t statusB = getStatusByte(fanLvl);

  // 1. Create a JSON Document (Reference Sheet Syntax: JsonDocument doc;)
  JsonDocument doc;

  // 2. Add Key and Value pairs (Reference Sheet Syntax: doc["key"] = value;)
  doc["room_status"] = roomOccupied ? "Occupied" : "Free";
  doc["average_temp"] = avgTemp;
  doc["fan_level"] = fanLvl;
  doc["status_byte"] = statusB;

  // 3. Serialize JSON to String (Reference Sheet Syntax: serializeJson(doc, output))
  String jsonResponse;
  serializeJson(doc, jsonResponse);

  // 4. Send HTTP 200 response to client
  server.send(200, "application/json", jsonResponse);
}

// Web Server Handler for Root URL "/"
void handleRootPage() {
  String html = "<html><body><h1>ESP32 Access Point Active</h1>";
  html += "<p>Access the JSON data endpoint at: <a href='/data'>/data</a></p>";
  html += "</body></html>";
  server.send(200, "text/html", html);
}


void setup() {
  pinMode(LED_RED, OUTPUT); // set the LED pins as output
  pinMode(LED_GREEN, OUTPUT);
  
  digitalWrite(LED_RED, LOW); // turn off the LEDs starting state
  digitalWrite(LED_GREEN, LOW);

  Serial.begin(115200); // start the serial communication
  SPI.begin(); // start the SPI bus
  rfid.PCD_Init(); // initialize the RFID reader

  Serial.println("Initializing SD card...");
  if (SD.begin(SDchipSelect)){
    Serial.println("SD card Found");
  } else {
    Serial.println("SD card not found");
  }

  dataFile = SD.open("/checkins.csv", FILE_WRITE); // This creates the file in esp32's format
  if (dataFile) {
    dataFile.println("Time,Event"); // write the header to the file
    dataFile.close(); // close the file to save the changes
  }
  

  Serial.println("tap a card...");
  Serial.println(" Room: FREE");
  
  WiFi.softAP(ssid, password);
  Serial.print("AP IP Address: ");
  Serial.println(WiFi.softAPIP());
  
  server.on("/", handleRootPage);
  server.on("/data", handleDataPage);
  server.begin();



}

void loop() {
  if (rfid.PICC_IsNewCardPresent() && rfid.PICC_ReadCardSerial()) {
    String uid = getUID();
    onCardScanned(uid);
    rfid.PICC_HaltA();
    rfid.PCD_StopCrypto1();
  }

   // Timer
  if (indicatorOn == true){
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
  server.handleClient(); // handle web server requests
}