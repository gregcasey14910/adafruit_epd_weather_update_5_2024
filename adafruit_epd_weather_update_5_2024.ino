// SPDX-FileCopyrightText: 2019 Dan Cogliano for Adafruit Industries
//
// SPDX-License-Identifier: MIT

#include <time.h>
#include <Adafruit_GFX.h>    // Core graphics library
#include <Adafruit_ThinkInk.h>
#include <Adafruit_NeoPixel.h>
#include <ArduinoJson.h>        //https://github.com/bblanchon/ArduinoJson
#include <SPI.h>
#include <WiFiNINA.h>
#include <Adafruit_SleepyDog.h>  // hardware watchdog: auto-reset if the sketch hangs

#include "secrets.h"
#include "OpenWeatherMap.h"




#include "Fonts/meteocons48pt7b.h"
#include "Fonts/meteocons24pt7b.h"
#include "Fonts/meteocons20pt7b.h"
#include "Fonts/meteocons16pt7b.h"

#include "Fonts/moon_phases20pt7b.h"
#include "Fonts/moon_phases36pt7b.h"

#include <Fonts/FreeSans9pt7b.h>
#include <Fonts/FreeSans12pt7b.h>
#include <Fonts/FreeSans18pt7b.h>
#include <Fonts/FreeSansBold9pt7b.h>
#include <Fonts/FreeSansBold12pt7b.h>
#include <Fonts/FreeSansBold24pt7b.h>

#define SRAM_CS     8
#define EPD_CS      10
#define EPD_DC      9  
#define EPD_RESET -1
#define EPD_BUSY -1

#define NEOPIXELPIN   40

// This is for the 2.7" tricolor EPD
ThinkInk_270_Tricolor_C44 gfx(EPD_DC, EPD_RESET, EPD_CS, SRAM_CS, EPD_BUSY);

AirliftOpenWeatherMap owclient(&Serial);
OpenWeatherMapCurrentData owcdata;
OpenWeatherMapForecastData owfdata[3];

Adafruit_NeoPixel neopixel = Adafruit_NeoPixel(1, NEOPIXELPIN, NEO_GRB + NEO_KHZ800);

  const char *moonphasenames[29] = {
    "New Moon",
    "Waxing Crescent",
    "Waxing Crescent",
    "Waxing Crescent",
    "Waxing Crescent",
    "Waxing Crescent",
    "Waxing Crescent",
    "Quarter",
    "Waxing Gibbous",
    "Waxing Gibbous",
    "Waxing Gibbous",
    "Waxing Gibbous",
    "Waxing Gibbous",
    "Waxing Gibbous",
    "Full Moon",
    "Waning Gibbous",
    "Waning Gibbous",
    "Waning Gibbous",
    "Waning Gibbous",
    "Waning Gibbous",
    "Waning Gibbous",
    "Last Quarter",
    "Waning Crescent",
    "Waning Crescent",
    "Waning Crescent",
    "Waning Crescent",
    "Waning Crescent",
    "Waning Crescent",
    "Waning Crescent"
};

int8_t readButtons(void) {
  uint16_t reading = analogRead(A3);
  //Serial.println(reading);

  if (reading > 600) {
    return 0; // no buttons pressed
  }
  if (reading > 400) {
    return 4; // button D pressed
  }
  if (reading > 250) {
    return 3; // button C pressed
  }
  if (reading > 125) {
    return 2; // button B pressed
  }
  return 1; // Button A pressed
}

bool wifi_connect(){
  Serial.print("Connecting to WiFi... ");

  if (WiFi.status() == WL_CONNECTED) {
    Serial.println("Already connected.");
    return true;
  }

  // WiFi.end() fully powers down the NINA module before reconnecting.
  // WiFi.disconnect() alone leaves it in a partial state that causes
  // frequent reconnect failures on the next attempt.
  WiFi.end();
  delay(2000);

  neopixel.setPixelColor(0, neopixel.Color(0, 0, 255));
  neopixel.show();

  WiFi.begin(WIFI_SSID, WIFI_PASSWORD);

  int wifitimeout = 30;
  int wifistatus;
  while ((wifistatus = WiFi.status()) != WL_CONNECTED && wifitimeout > 0) {
    Watchdog.reset();
    delay(1000);
    Serial.print(".");
    wifitimeout--;
  }

  neopixel.setPixelColor(0, neopixel.Color(0, 0, 0));
  neopixel.show();

  if (wifistatus != WL_CONNECTED) {
    Serial.println("\nWiFi timeout. Status: " + String(wifistatus));
    WiFi.end();
    return false;
  }

  Serial.print("\nConnected! IP: ");
  Serial.println(WiFi.localIP());
  return true;
}

void wget(String &url, int port, char *buff)
{
  int pos1 = url.indexOf("/",0);
  int pos2 = url.indexOf("/",8);
  String host = url.substring(pos1+2,pos2);
  String path = url.substring(pos2);
  Serial.println("to wget(" + host + "," + path + "," + port + ")");
  Serial.println(host);
  Serial.println(path);
  Serial.println(port);
  Serial.println(buff);
  wget(host, path, port, buff);
}

void wget(String &host, String &path, int port, char *buff)
{
  WiFiSSLClient client;

  neopixel.setPixelColor(0, neopixel.Color(0, 0, 255));
  neopixel.show();
  client.stop();
  
  // Make sure WiFi is still connected
  if(WiFi.status() != WL_CONNECTED) {
    Serial.println("WiFi not connected, cannot fetch data");
    buff[0] = '\0';
    neopixel.setPixelColor(0, neopixel.Color(0, 0, 0));
    neopixel.show(); 
    return;
  }

  Serial.println("Attempting to connect to " + host + ":" + String(port));
  
  if (client.connect(host.c_str(), port)) {
    Serial.println("Connected to server");
    Serial.println("--------------------------------------------------");
    Serial.println("GET: " + path);
    Serial.println("Host: " + host);
    Serial.println("--------------------------------------------------");

    client.println(String("GET ") + path + String(" HTTP/1.1"));
    client.println("Host: " + host);
    client.println("Connection: close");
    client.println();

    // Wait for response with timeout
    unsigned long timeout = millis();
    while (client.available() == 0) {
      Watchdog.reset();
      if (millis() - timeout > 10000) {
        Serial.println("Client timeout!");
        client.stop();
        buff[0] = '\0';
        neopixel.setPixelColor(0, neopixel.Color(0, 0, 0));
        neopixel.show(); 
        return;
      }
      delay(100);
    }
   
    uint32_t bytes = 0;
    int capturepos = 0;
    bool capture = false;
    int linelength = 0;
    char lastc = '\0';
    
    // Overall cap on the download so a stalled connection can't loop forever
    unsigned long readStart = millis();
    while((client.connected() || client.available()) && (millis() - readStart < 20000))
    {
      Watchdog.reset();
      while (client.available()) {
        char c = client.read();
        Serial.print(c);
        if((c == '\n') && (lastc == '\r'))
        {
          if(linelength == 0)
          {
            capture = true;
          }
          linelength = 0;
        }
        else if(capture && capturepos < 3999)  // Prevent buffer overflow
        {
          buff[capturepos++] = c;
        }
        else
        {
          if((c != '\n') && (c != '\r'))
            linelength++;
        }
        lastc = c;
        bytes++;
      }
      delay(1);  // Small delay to allow more data to arrive
    }
    
    Serial.println();
    Serial.println("Disconnecting from server.");
    client.stop();
    buff[capturepos] = '\0';
    Serial.println("Captured " + String(capturepos) + " bytes");
  }
  else
  {
    Serial.println("Problem connecting to " + host + ":" + String(port));
    Serial.println("WiFi status: " + String(WiFi.status()));
    buff[0] = '\0';
  }
  
  neopixel.setPixelColor(0, neopixel.Color(0, 0, 0));
  neopixel.show(); 
}

int getStringLength(String s)
{
  int16_t  x = 0, y = 0;
  uint16_t w, h;
  gfx.getTextBounds(s, 0, 0, &x, &y, &w, &h);
  return w + x;
}

/*
return value is percent of moon cycle ( from 0.0 to 0.999999), i.e.:

0.0: New Moon
0.125: Waxing Crescent Moon
0.25: Quarter Moon
0.375: Waxing Gibbous Moon
0.5: Full Moon
0.625: Waning Gibbous Moon
0.75: Last Quarter Moon
0.875: Waning Crescent Moon

*/
float getMoonPhase(time_t tdate)
{

  time_t newmoonref = 1263539460; //known new moon date (2010-01-15 07:11)
  // moon phase is 29.5305882 days, which is 2551442.82048 seconds
  float phase = abs( tdate - newmoonref) / (double)2551442.82048;
  phase -= (int)phase; // leave only the remainder
  if(newmoonref > tdate)
  phase = 1 - phase;
  return phase;
}

int g_retryCount = 0;

// Top-left corner of the current view's date header (set while drawing it).
// The logo is only drawn if it won't overlap this text.
int g_headerX = 999, g_headerY = 999;

void noteHeader(int x, int baseline, const GFXfont *font, const char *text)
{
  int16_t bx, by; uint16_t bw, bh;
  gfx.setFont(font);
  gfx.getTextBounds(text, x, baseline, &bx, &by, &bw, &bh);
  g_headerX = bx;
  g_headerY = by;
}

// After this many consecutive failed fetches (~30 s apart), force a reboot.
#define MAX_RETRIES_BEFORE_REBOOT 20

// ---- Reboot indicator ("R") ----
// Set on every boot (power-up, watchdog reset, or forced reboot) since RAM is
// cleared by any reset. Cleared at local midnight or by pressing button A.
bool g_rebootFlag = true;
long g_rebootFlagDay = -1;        // local day number when R was first time-stamped

// ---- Simple software clock, synced on each successful fetch ----
bool          g_clockValid  = false;
unsigned long g_syncEpoch   = 0;  // UTC seconds at last sync
unsigned long g_syncMillis  = 0;  // millis() at last sync

void syncClock(unsigned long epoch)
{
  if (epoch < 1600000000UL) return;   // reject garbage / unsynced values
  g_syncEpoch  = epoch;
  g_syncMillis = millis();
  g_clockValid = true;
}

long localDayNumber()
{
  unsigned long nowUtc = g_syncEpoch + (millis() - g_syncMillis) / 1000;
  return (long)((nowUtc + owcdata.timezone) / 86400UL);
}

// Returns true if the R flag was just cleared because local midnight passed.
bool checkMidnightClear()
{
  if (!g_rebootFlag || !g_clockValid) return false;
  long today = localDayNumber();
  if (g_rebootFlagDay < 0) { g_rebootFlagDay = today; return false; }
  if (today != g_rebootFlagDay) {
    g_rebootFlag = false;
    Serial.println("Midnight passed: reboot indicator cleared");
    return true;
  }
  return false;
}

void forceReboot(const char *why)
{
  Serial.print("FORCED REBOOT: ");
  Serial.println(why);
  Serial.flush();
  delay(100);
  NVIC_SystemReset();
}

// Call after every g_retryCount++.
void checkRetryLimit()
{
  if (g_retryCount >= MAX_RETRIES_BEFORE_REBOOT)
    forceReboot("too many consecutive fetch failures");
}

void drawRebootFlag()
{
  if (!g_rebootFlag) return;
  gfx.setFont(&FreeSansBold9pt7b);
  gfx.setTextColor(EPD_RED);
  gfx.setCursor(gfx.width() - getStringLength("R") - 3, 14);
  gfx.print("R");
  gfx.setTextColor(EPD_BLACK);
}

// Echo Way Engineering logo, top-left: red sonar "ping" (dot + 3 arcs),
// one space, then "EWE" in black. Occupies roughly x 1..33, y 1..11.
void drawLogo()
{
  // Logo box is x 1..33, y 1..11. Skip it if the date header would collide.
  const int LOGO_RIGHT = 33, LOGO_BOTTOM = 11, GAP = 3;
  if (g_headerX <= LOGO_RIGHT + GAP && g_headerY <= LOGO_BOTTOM + GAP) {
    Serial.println("Logo skipped: header too wide");
    return;
  }
  const int cx = 2, cy = 6;              // ping origin
  gfx.fillCircle(cx, cy, 1, EPD_RED);
  const int radii[3] = {3, 5, 7};
  for (int r : radii) {
    for (int deg = -45; deg <= 45; deg += 3) {
      float a = deg * PI / 180.0;
      gfx.drawPixel(cx + (int)lround(r * cos(a)), cy + (int)lround(r * sin(a)), EPD_RED);
    }
  }
  gfx.setFont();                          // 6x8 system font (same as moon phase name)
  gfx.setTextColor(EPD_BLACK);
  gfx.setCursor(cx + 7 + 1 + 6, cy - 3);  // outer arc + 1px + one 6px space
  gfx.print("EWE");
}

// Status overlays drawn on every view just before display():
// logo (top-left), retry count + red R (top-right).
void drawRetryCount()
{
  drawLogo();
  drawRebootFlag();
  if (g_retryCount == 0) return;
  String n = String(g_retryCount);
  gfx.setFont(&FreeSansBold9pt7b);
  int rx = gfx.width() - 3 - (g_rebootFlag ? getStringLength("R") + 4 : 0);
  gfx.setFont();                          // small, sits left of the R
  gfx.setTextColor(EPD_RED);
  gfx.setCursor(rx - 6 * n.length(), 3);
  gfx.print(n);
  gfx.setTextColor(EPD_BLACK);
}

void displayError(String str)
{
    // show error on display
    neopixel.setPixelColor(0, neopixel.Color(255, 0, 0));
    neopixel.show(); 

    Serial.println(str);

    gfx.setTextColor(EPD_BLACK);
    gfx.powerUp();
    gfx.clearBuffer();
    gfx.setTextWrap(true);
    gfx.setCursor(10,60);
    gfx.setFont(&FreeSans12pt7b);
    gfx.print(str);
    Watchdog.reset();
    gfx.display();
    neopixel.setPixelColor(0, neopixel.Color(0, 0, 0));
    neopixel.show();
}

void displayHeading(OpenWeatherMapCurrentData &owcdata)
{

  time_t local = owcdata.observationTime + owcdata.timezone;
  struct tm *timeinfo = gmtime(&local);
  char datestr[80];
  // date
  //strftime(datestr,80,"%a, %d %b %Y",timeinfo);
  strftime(datestr,80,"%a, %b %d",timeinfo);
  gfx.setFont(&FreeSans18pt7b);
  noteHeader((gfx.width()-getStringLength(datestr))/2, 30, &FreeSans18pt7b, datestr);
  gfx.setFont(&FreeSans18pt7b);
  gfx.setCursor((gfx.width()-getStringLength(datestr))/2,30);
  gfx.print(datestr);
  
  // city
  strftime(datestr,80,"%A",timeinfo);
  gfx.setFont(&FreeSansBold12pt7b);
  gfx.setCursor((gfx.width()-getStringLength(owcdata.cityName))/2,60);
  gfx.print(owcdata.cityName);
}

void displayForecastDays(OpenWeatherMapCurrentData &owcdata, OpenWeatherMapForecastData owfdata[], int count = 3)
{
  for(int i=0; i < count; i++)
  {
    // day

    time_t local = owfdata[i].observationTime + owcdata.timezone;
    struct tm *timeinfo = gmtime(&local);
    char strbuff[80];
    strftime(strbuff,80,"%I",timeinfo);
    String datestr = String(atoi(strbuff));
    strftime(strbuff,80,"%p",timeinfo);
    // convert AM/PM to lowercase
    strbuff[0] = tolower(strbuff[0]);
    strbuff[1] = tolower(strbuff[1]);
    datestr = datestr + " " + String(strbuff);
    gfx.setFont(&FreeSans9pt7b);
    gfx.setCursor(i*gfx.width()/3 + (gfx.width()/3-getStringLength(datestr))/2,94);
    gfx.print(datestr);
    
    // weather icon
    String wicon = owclient.getMeteoconIcon(owfdata[i].icon);
    gfx.setFont(&meteocons20pt7b);
    gfx.setCursor(i*gfx.width()/3 + (gfx.width()/3-getStringLength(wicon))/2,134);
    gfx.print(wicon);
  
    // weather main description
    gfx.setFont(&FreeSans9pt7b);
    gfx.setCursor(i*gfx.width()/3 + (gfx.width()/3-getStringLength(owfdata[i].main))/2,154);
    gfx.print(owfdata[i].main);

    // temperature
    int itemp = (int)(owfdata[i].temp + .5);
    int color = EPD_BLACK;
    if((OWM_METRIC && itemp >= METRIC_HOT)|| (!OWM_METRIC && itemp >= ENGLISH_HOT))
      color = EPD_RED;
    gfx.setTextColor(color);
    gfx.setFont(&FreeSans9pt7b);
    gfx.setCursor(i*gfx.width()/3 + (gfx.width()/3-getStringLength(String(itemp)))/2,172);
    gfx.print(itemp);
    gfx.drawCircle(i*gfx.width()/3 + (gfx.width()/3-getStringLength(String(itemp)))/2 + getStringLength(String(itemp)) + 6,163,3,color);
    gfx.drawCircle(i*gfx.width()/3 + (gfx.width()/3-getStringLength(String(itemp)))/2 + getStringLength(String(itemp)) + 6,163,2,color); 
    gfx.setTextColor(EPD_BLACK);   
  }  
}

void displayForecast(OpenWeatherMapCurrentData &owcdata, OpenWeatherMapForecastData owfdata[], int count = 3)
{
  gfx.powerUp();
  gfx.clearBuffer();
  neopixel.setPixelColor(0, neopixel.Color(0, 255, 0));
  neopixel.show();  

  gfx.setTextColor(EPD_BLACK);
  displayHeading(owcdata);

  displayForecastDays(owcdata, owfdata, count);
  drawRetryCount();
  Watchdog.reset();  // e-paper refresh blocks ~13.5 s
  gfx.display();
  gfx.powerDown();
  neopixel.setPixelColor(0, neopixel.Color(0, 0, 0));
  neopixel.show();
}

void displayAllWeather(OpenWeatherMapCurrentData &owcdata, OpenWeatherMapForecastData owfdata[], int count = 3)
{
  gfx.powerUp();
  gfx.clearBuffer();
  neopixel.setPixelColor(0, neopixel.Color(0, 255, 0));
  neopixel.show();  

  gfx.setTextColor(EPD_BLACK);

  // date string
  time_t local = owcdata.observationTime + owcdata.timezone;
  struct tm *timeinfo = gmtime(&local);
  char datestr[80];
  // date
  //strftime(datestr,80,"%a, %d %b %Y",timeinfo);
  strftime(datestr,80,"%a, %b %d %Y",timeinfo);
  gfx.setFont(&FreeSans9pt7b);
  noteHeader((gfx.width()-getStringLength(datestr))/2, 14, &FreeSans9pt7b, datestr);
  gfx.setFont(&FreeSans9pt7b);
  gfx.setCursor((gfx.width()-getStringLength(datestr))/2,14);
  gfx.print(datestr);
  
  // weather icon
  String wicon = owclient.getMeteoconIcon(owcdata.icon);
  gfx.setFont(&meteocons24pt7b);
  gfx.setCursor((gfx.width()/3-getStringLength(wicon))/2,56);
  gfx.print(wicon);

  // weather main description
  gfx.setFont(&FreeSans9pt7b);
  gfx.setCursor((gfx.width()/3-getStringLength(owcdata.main))/2,72);
  gfx.print(owcdata.main);

  // temperature
  gfx.setFont(&FreeSansBold24pt7b);
  int itemp = owcdata.temp + .5;
  int color = EPD_BLACK;
  if((OWM_METRIC && (int)itemp >= METRIC_HOT)|| (!OWM_METRIC && (int)itemp >= ENGLISH_HOT))
    color = EPD_RED;
  gfx.setTextColor(color);
  gfx.setCursor(gfx.width()/3 + (gfx.width()/3-getStringLength(String(itemp)))/2,58);
  gfx.print(itemp);
  gfx.setTextColor(EPD_BLACK);

  // draw temperature degree as a circle (not available as font character
  gfx.drawCircle(gfx.width()/3 + (gfx.width()/3 + getStringLength(String(itemp)))/2 + 8, 58-30,4,color);
  gfx.drawCircle(gfx.width()/3 + (gfx.width()/3 + getStringLength(String(itemp)))/2 + 8, 58-30,3,color);

  // draw moon
  // draw Moon Phase
  float moonphase = getMoonPhase(owcdata.observationTime);
  int moonage = 29.5305882 * moonphase;
  //Serial.println("moon age: " + String(moonage));
  // convert to appropriate icon
  String moonstr = String((char)((int)'A' + (int)(moonage*25./30)));
  gfx.setFont(&moon_phases20pt7b);
  // font lines look a little thin at this size, drawing it a few times to thicken the lines
  gfx.setCursor(2*gfx.width()/3 + (gfx.width()/3-getStringLength(moonstr))/2,56);
  gfx.print(moonstr);  
  gfx.setCursor(2*gfx.width()/3 + (gfx.width()/3-getStringLength(moonstr))/2+1,56);
  gfx.print(moonstr);  
  gfx.setCursor(2*gfx.width()/3 + (gfx.width()/3-getStringLength(moonstr))/2,56-1);
  gfx.print(moonstr);  

  // draw moon phase name
  int currentphase = moonphase * 28. + .5;
  gfx.setFont(); // system font (smallest available)
  gfx.setCursor(2*gfx.width()/3 + max(0,(gfx.width()/3 - getStringLength(moonphasenames[currentphase]))/2),62);
  gfx.print(moonphasenames[currentphase]);


  displayForecastDays(owcdata, owfdata, count);
  drawRetryCount();
  Watchdog.reset();  // e-paper refresh blocks ~13.5 s
  gfx.display();
  gfx.powerDown();
  neopixel.setPixelColor(0, neopixel.Color(0, 0, 0));
  neopixel.show();

}

void displayCurrentConditions(OpenWeatherMapCurrentData &owcdata)
{
  gfx.powerUp();
  gfx.clearBuffer();
  neopixel.setPixelColor(0, neopixel.Color(0, 255, 0));
  neopixel.show();  

  gfx.setTextColor(EPD_BLACK);
  displayHeading(owcdata);

  // weather icon
  String wicon = owclient.getMeteoconIcon(owcdata.icon);
  gfx.setFont(&meteocons48pt7b);
  gfx.setCursor((gfx.width()/2-getStringLength(wicon))/2,156);
  gfx.print(wicon);

  // weather main description
  gfx.setFont(&FreeSans9pt7b);
  gfx.setCursor(gfx.width()/2 + (gfx.width()/2-getStringLength(owcdata.main))/2,160);
  gfx.print(owcdata.main);

  // temperature
  gfx.setFont(&FreeSansBold24pt7b);
  int itemp = owcdata.temp + .5;
  int color = EPD_BLACK;
  if((OWM_METRIC && (int)itemp >= METRIC_HOT)|| (!OWM_METRIC && (int)itemp >= ENGLISH_HOT))
    color = EPD_RED;
  gfx.setTextColor(color);
  gfx.setCursor(gfx.width()/2 + (gfx.width()/2-getStringLength(String(itemp)))/2,130);
  gfx.print(itemp);
  gfx.setTextColor(EPD_BLACK);
  
  // draw temperature degree as a circle (not available as font character
  gfx.drawCircle(gfx.width()/2 + (gfx.width()/2 + getStringLength(String(itemp)))/2 + 10, 130-26,4,color);
  gfx.drawCircle(gfx.width()/2 + (gfx.width()/2 + getStringLength(String(itemp)))/2 + 10, 130-26,3,color);

  drawRetryCount();
  Watchdog.reset();  // e-paper refresh blocks ~13.5 s
  gfx.display();
  gfx.powerDown();
  neopixel.setPixelColor(0, neopixel.Color(0, 0, 0));
  neopixel.show(); 
}

void displaySunMoon(OpenWeatherMapCurrentData &owcdata)
{
  
  gfx.powerUp();
  gfx.clearBuffer();
  neopixel.setPixelColor(0, neopixel.Color(0, 255, 0));
  neopixel.show();  

  gfx.setTextColor(EPD_BLACK);
  displayHeading(owcdata);

  // draw Moon Phase
  float moonphase = getMoonPhase(owcdata.observationTime);
  int moonage = 29.5305882 * moonphase;
  // convert to appropriate icon
  String moonstr = String((char)((int)'A' + (int)(moonage*25./30)));
  gfx.setFont(&moon_phases36pt7b);
  gfx.setCursor((gfx.width()/3-getStringLength(moonstr))/2,140);
  gfx.print(moonstr);

  // draw moon phase name
  int currentphase = moonphase * 28. + .5;
  gfx.setFont(&FreeSans9pt7b);
  gfx.setCursor(gfx.width()/3 + max(0,(gfx.width()*2/3 - getStringLength(moonphasenames[currentphase]))/2),110);
  gfx.print(moonphasenames[currentphase]);

  // draw sunrise/sunset

  // sunrise/sunset times
  // sunrise

  time_t local = owcdata.sunrise + owcdata.timezone + 30;  // round to nearest minute
  struct tm *timeinfo = gmtime(&local);
  char strbuff[80];
  strftime(strbuff,80,"%I",timeinfo);
  String datestr = String(atoi(strbuff));
  strftime(strbuff,80,":%M %p",timeinfo);
  datestr = datestr + String(strbuff) + " - ";
  // sunset
  local = owcdata.sunset + owcdata.timezone + 30; // round to nearest minute
  timeinfo = gmtime(&local);
  strftime(strbuff,80,"%I",timeinfo);
  datestr = datestr + String(atoi(strbuff));
  strftime(strbuff,80,":%M %p",timeinfo);
  datestr = datestr + String(strbuff);

  gfx.setFont(&FreeSans9pt7b);
  int datestrlen = getStringLength(datestr);
  int xpos = (gfx.width() - datestrlen)/2;
  gfx.setCursor(xpos,166);
  gfx.print(datestr);

  // draw sunrise icon
  // sun icon is "B"
  String wicon = "B";
  gfx.setFont(&meteocons16pt7b);
  gfx.setCursor(xpos - getStringLength(wicon) - 12,174);
  gfx.print(wicon);

  // draw sunset icon
  // sunset icon is "A"
  wicon = "A";
  gfx.setCursor(xpos + datestrlen + 12,174);
  gfx.print(wicon);

  drawRetryCount();
  Watchdog.reset();  // e-paper refresh blocks ~13.5 s
  gfx.display();
  gfx.powerDown();
  neopixel.setPixelColor(0, neopixel.Color(0, 0, 0));
  neopixel.show(); 
}

void setup() {
  Serial.begin(115200);
  while(!Serial && millis() < 5000); // Wait up to 5 seconds for Serial
  
  neopixel.begin();
  neopixel.show();
  
  gfx.begin();
  Serial.println("ePaper display initialized");
  gfx.setRotation(2);
  gfx.setTextWrap(false);

  // Check for WiFi module ONCE at startup
  Serial.print("Checking for WiFi module... ");
  if(WiFi.status() == WL_NO_MODULE) {
    Serial.println("FAILED!");
    displayError("WiFi module not found! Check hardware connection.");
    while(true) {
      delay(10000);  // Just wait forever, hardware issue
    }
  }
  Serial.println("OK");

  String fv = WiFi.firmwareVersion();
  Serial.println("WiFi firmware version: " + fv);
  if (fv < "1.0.0") {
    Serial.println("Warning: Please upgrade the WiFi firmware");
  }

  // Start the hardware watchdog. If loop() stops feeding it for ~16 s
  // (e.g. the NINA WiFi chip wedges the SPI bus), the M4 resets itself --
  // same as pressing the Reset button.
  int wdtms = Watchdog.enable(16000);
  Serial.println("Watchdog enabled: " + String(wdtms) + " ms");
}

void renderCurrentView(uint8_t view)
{
  switch(view) {
    case 1: displayAllWeather(owcdata, owfdata, 3);    break;
    case 2: displayCurrentConditions(owcdata);          break;
    case 3: displaySunMoon(owcdata);                   break;
  }
}

void loop() {
  char data[4000];
  static uint32_t timer = millis();
  static uint8_t lastbutton = 1;
  static bool firsttime = true;
  static bool dataValid = false;  // Track if we have valid weather data

  Watchdog.reset();
  int button = readButtons();
  
  // update weather data at specified interval or when button 4 is pressed
  if((millis() - timer >= 1000UL*60*UPDATE_INTERVAL) || (button == 4) || firsttime)  // subtraction form survives millis() rollover
  {
    Serial.println("\n=======================================================");
    Serial.println("Getting weather data...");
    Serial.println("=======================================================");
    firsttime = false;
    timer = millis();
    
    // --- WiFi connect (single attempt; wifi_connect does full module reset) ---
    if (!wifi_connect()) {
      g_retryCount++;
      checkRetryLimit();
      Serial.println("WiFi failed. Retry #" + String(g_retryCount) + " in 30 sec");
      if (dataValid) renderCurrentView(lastbutton);
      timer = millis() - (1000*60*UPDATE_INTERVAL) + 30000;
      return;
    }

    // --- Fetch current weather ---
    String urlc = owclient.buildUrlCurrent(OWM_KEY, OWM_LOCATION);
    Serial.println("Fetching: " + urlc);
    wget(urlc, 443, data);

    if (strlen(data) == 0 || !owclient.updateCurrent(owcdata, data)) {
      Serial.println("Current weather fetch/parse failed");
      g_retryCount++;
      checkRetryLimit();
      WiFi.end();
      if (dataValid) renderCurrentView(lastbutton);
      timer = millis() - (1000*60*UPDATE_INTERVAL) + 30000;
      return;
    }
    Serial.println("Current weather OK (" + String(strlen(data)) + " bytes)");

    // --- Fetch forecast ---
    String urlf = owclient.buildUrlForecast(OWM_KEY, OWM_LOCATION);
    Serial.println("Fetching: " + urlf);
    wget(urlf, 443, data);

    bool forecastOk = strlen(data) > 0
      && owclient.updateForecast(owfdata[0], data, 0)
      && owclient.updateForecast(owfdata[1], data, 2)
      && owclient.updateForecast(owfdata[2], data, 4);

    if (!forecastOk) {
      Serial.println("Forecast fetch/parse failed");
      g_retryCount++;
      checkRetryLimit();
      WiFi.end();
      if (dataValid) renderCurrentView(lastbutton);
      timer = millis() - (1000*60*UPDATE_INTERVAL) + 30000;
      return;
    }
    Serial.println("Forecast OK (" + String(strlen(data)) + " bytes)");

    // --- Success ---
    Serial.println("All weather data updated successfully!");
    g_retryCount = 0;
    dataValid = true;
    {
      // Prefer NTP time from the WiFi module; fall back to the weather timestamp
      unsigned long ntp = WiFi.getTime();
      syncClock(ntp ? ntp : (unsigned long)owcdata.observationTime);
      checkMidnightClear();   // redraw below will reflect a cleared R
    }
    WiFi.end();
    Serial.println("WiFi powered down");

    renderCurrentView(lastbutton);
  }

  // Clear the R at local midnight even between weather updates
  if (dataValid && checkMidnightClear()) {
    renderCurrentView(lastbutton);
  }

  if (button == 0) {
    return;
  }

  Serial.print("Button "); Serial.print(button); Serial.println(" pressed");

  // Button A first clears the reboot indicator, then does its normal job
  if (button == 1 && g_rebootFlag) {
    g_rebootFlag = false;
    Serial.println("Reboot indicator cleared by button A");
  }

  if (dataValid && button >= 1 && button <= 3) {
    lastbutton = button;
    renderCurrentView(lastbutton);
  } else if (!dataValid) {
    Serial.println("No valid weather data to display yet");
  }
  
  // wait until button is released
  while (readButtons()) {
    Watchdog.reset();
    delay(10);
  }

}