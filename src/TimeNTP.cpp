/**
 * @file TimeNTP.cpp
 * @brief Time NTP - Synchronize time with Network Time Protocol
 *
 * @copyright Copyright (c) 2025 rob040@users.github.com
 * @license This code is licensed under MIT license (see LICENSE.txt for details)
 *
 * Based on example code from TimeLib
 *
 * Note that on ESP8266 the time_t type is 64 bits! passing it back and forth,
 * and doing operations on it wil cost extra performance.
 */

#include <Arduino.h>
#include <TimeLib.h> // https://github.com/PaulStoffregen/Time
#include <ESP8266WiFi.h>
#include <WiFiUdp.h>
#include "TimeNTP.h"


// NTP Server settings:
static const char ntpServerNameDefault[] PROGMEM = "1.pool.ntp.org";
static char ntpServerName[NTPSERVER_MAX_LEN]; // buffer to hold NTP server name
static char posixTimeZone[TIMEZONE_MAX_LEN]; // manual time zone, e.g. "CET-1CEST,M3.5.0,M10.5.0/3"; empty when not used
static int timeZoneSec;     // UTC TZ offset in seconds (e.g. 3600 for UTC+1, -18000 for UTC-5)

WiFiUDP Udp;
const unsigned int localPort = 8888;  // local port to listen for UDP packets

static void sendNTPpacket(IPAddress &address);

/* setup the NTP client
 * Note: no TimeLib sync provider is used. TimeLib would call it from any now() call, stalling the display at
 * inconvenient moments. The main program calls getNtpTime() on its own schedule instead.
 */
void timeNTPsetup()
{
  if (ntpServerName[0] == 0) {
    // if ntpServerName is not set, initialize it with default value
    set_ntpServerName(0);
  }
  Serial.println(F("NTP: Starting UDP"));
  Udp.begin(localPort);
  Serial.print(F("Local port: "));
  Serial.println(Udp.localPort());
}

/* set the NTP server name to use for time synchronization
 * serverName: null or empty string to reset to default, otherwise the new server name (max NTPSERVER_MAX_LEN-1 chars)
 * returns pointer to current NTP server name
 */
const char* set_ntpServerName(const char* serverName) {
  memset(ntpServerName, 0, sizeof(ntpServerName)); // clear buffer
  if ((serverName == 0) || serverName[0] == 0) {
    // if serverName is not set, initialize it with default value
    strcpy_P(ntpServerName, ntpServerNameDefault); // copy default server name from PROGMEM
  } else {
    strncpy(ntpServerName, serverName, sizeof(ntpServerName) - 1); // copy serverName to buffer, ensuring length limit and null termination
  }
  Serial.print(F("NTP server set to: "));
  Serial.println(ntpServerName);
  return ntpServerName;
}

/* set the time zone offset in seconds
 * timeZoneSeconds: UTC offset in seconds (e.g. 3600 for UTC+1, -18000 for UTC-5)
 * When the clock is already running, it is shifted to the new time zone immediately.
 * returns true if the time zone was changed, false if it was the same as before
 */
bool set_timeZoneSec(int timeZoneSeconds)
{
  if (timeZoneSec == timeZoneSeconds) return false;
  Serial.print(F("New timezone set: "));
  Serial.println(timeZoneSeconds);
  if (timeStatus() != timeNotSet) {
    adjustTime((long)timeZoneSeconds - timeZoneSec);
  }
  timeZoneSec = timeZoneSeconds;
  return true;
}

int get_timeZoneSec()
{
  return timeZoneSec;
}

/* set the manual time zone as POSIX TZ string, including the daylight saving rules
 * tz: e.g. "CET-1CEST,M3.5.0,M10.5.0/3"; null or empty when the time zone comes from the weather location
 */
bool set_posixTimeZone(const char* tz)
{
  memset(posixTimeZone, 0, sizeof(posixTimeZone));
  if (tz != 0) strncpy(posixTimeZone, tz, sizeof(posixTimeZone) - 1);
  setenv("TZ", (posixTimeZone[0] != 0) ? posixTimeZone : "UTC0", 1);
  tzset();
  updateManualTimeZone();
  return hasManualTimeZone();
}

bool hasManualTimeZone()
{
  return posixTimeZone[0] != 0;
}

// Offset of the manual time zone, in seconds, at the given moment
static int manualOffsetAt(time_t utc)
{
  struct tm lt;
  localtime_r(&utc, &lt);
  tmElements_t te;
  te.Year = CalendarYrToTm(lt.tm_year + 1900);
  te.Month = lt.tm_mon + 1;
  te.Day = lt.tm_mday;
  te.Hour = lt.tm_hour;
  te.Minute = lt.tm_min;
  te.Second = lt.tm_sec;
  return (int)(makeTime(te) - utc);
}

/* Apply the manual time zone (when used) to the running clock.
 * Call this every minute to follow the daylight saving changes.
 */
void updateManualTimeZone()
{
  if (hasManualTimeZone() && (timeStatus() != timeNotSet)) {
    set_timeZoneSec(manualOffsetAt(now() - timeZoneSec));
  }
}

/*-------- NTP code ----------*/

const int NTP_PACKET_SIZE = 48; // NTP time is in the first 48 bytes of message
uint8_t packetBuffer[NTP_PACKET_SIZE]; //buffer to hold incoming & outgoing packets

/* Verify an incoming NTP packet for basic validity
 * Returns true if the packet looks like a valid NTP response, false otherwise.
 * Note: this is not a full NTP implementation, just some basic checks to filter out invalid responses.
 */
static bool verifyNtpPacket(const uint8_t *buf, size_t len)
{
  if (len < NTP_PACKET_SIZE) {
    //Serial.println(F("NTP: packet too small"));
    return false;
  }
  // LI (2 bits), VN (3 bits), Mode (3 bits)
  uint8_t li   = (buf[0] >> 6) & 0x03;
  uint8_t vn   = (buf[0] >> 3) & 0x07;
  uint8_t mode = buf[0] & 0x07;
  uint8_t stratum = buf[1];

  // Expect a server response (mode 4) and a reasonable version (>=3)
  if (mode != 4) {
    //Serial.print(F("NTP: invalid mode ")); Serial.println(mode);
    return false;
  }
  if (vn < 3) {
    //Serial.print(F("NTP: unsupported version ")); Serial.println(vn);
    return false;
  }
  // LI == 3 indicates unsynchronized / alarm condition
  if (li == 3) {
    //Serial.println(F("NTP: leap indicator = alarm (unsynchronized)"));
    return false;
  }
  // Stratum 0 is a Kiss-o'-Death or unsynchronized server
  if (stratum == 0) {
    //Serial.println(F("NTP: stratum 0 (KOD or unsynchronized)"));
    return false;
  }
  // Ensure transmit timestamp (bytes 40..43) is non-zero
  bool txZero = true;
  for (int i = 40; i <= 43; ++i) {
    if (buf[i] != 0) { txZero = false; break; }
  }
  if (txZero) {
    //Serial.println(F("NTP: transmit timestamp is zero"));
    return false;
  }
  return true;
}

/* Get the current time from the NTP server
 * Returns the current local time as a time_t value (seconds since Jan 1, 1970), or 0 if unable to get the time.
 */
time_t getNtpTime()
{
  IPAddress ntpServerIP; // NTP server's ip address

  while (Udp.parsePacket() > 0) ; // discard any previously received packets
  Serial.println(F("NTP: Transmit Request"));
  if (strlen(ntpServerName) <= 3) {
    Serial.println(F("NTP: no server name set"));
    return 0;
  }
  // get a random server from the pool
  if (WiFi.hostByName(ntpServerName, ntpServerIP, 2000) != 1) {
    Serial.println(F("NTP: unable to resolve server name"));
    return 0;
  }
  Serial.print(ntpServerName);
  Serial.print(": ");
  Serial.println(ntpServerIP);
  sendNTPpacket(ntpServerIP);
  uint32_t beginWait = millis();
  while ((millis() - beginWait) < 600) { // only accept Time responses well within a second
    int size = Udp.parsePacket();
    if (size >= NTP_PACKET_SIZE) {
      Serial.println(F("NTP: Received Response"));
      Udp.read(packetBuffer, NTP_PACKET_SIZE);  // read packet into the buffer
      unsigned long secsSince1900;
      if (!verifyNtpPacket(packetBuffer, size)) {
        Serial.println(F("NTP: invalid packet"));
        return 0;
      }
      // convert four bytes starting at location 40 to a long integer
      secsSince1900 =  (unsigned long)packetBuffer[40] << 24;
      secsSince1900 |= (unsigned long)packetBuffer[41] << 16;
      secsSince1900 |= (unsigned long)packetBuffer[42] << 8;
      secsSince1900 |= (unsigned long)packetBuffer[43];
      secsSince1900 -= NTP_UNIXEPOCH; // convert NTP time to Unix time (seconds since Jan 1, 1970)
      if ((secsSince1900 < TIME_VALID_MIN) || (secsSince1900 > TIME_VALID_MAX)) {
        Serial.println(F("NTP: time out of range"));
        return 0;
      }
      if (hasManualTimeZone()) {
        timeZoneSec = manualOffsetAt(secsSince1900);
      }
      secsSince1900 += timeZoneSec;
      // NOTE: implicit conversion from 32-bit to 64-bit return value
      return secsSince1900;
    }
  }
  Serial.println(F("NTP: no response"));
  return 0; // return 0 if unable to get the time
}

// send an NTP request to the time server at the given address
void sendNTPpacket(IPAddress &address)
{
  // set all bytes in the buffer to 0
  memset(packetBuffer, 0, NTP_PACKET_SIZE);
  // Initialize values needed to form NTP request
  // (see URL above for details on the packets)
  packetBuffer[0] = 0b11100011;   // LI, Version, Mode
  packetBuffer[1] = 0;     // Stratum, or type of clock
  packetBuffer[2] = 6;     // Polling Interval
  packetBuffer[3] = 0xEC;  // Peer Clock Precision
  // 8 bytes of zero for Root Delay & Root Dispersion
  packetBuffer[12] = 49;
  packetBuffer[13] = 0x4E;
  packetBuffer[14] = 49;
  packetBuffer[15] = 52;
  // all NTP fields have been given values, now
  // you can send a packet requesting a timestamp:
  Udp.beginPacket(address, 123); //NTP requests are to port 123
  Udp.write(packetBuffer, NTP_PACKET_SIZE);
  Udp.endPacket();
}



