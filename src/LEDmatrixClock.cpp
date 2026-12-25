/**
 * @file LEDmatrixClock.cpp
 * @brief Main code file for the Marquee LED Matrix Clock and Weather display
 * @copyright Parts Copyright (c) 2018 David Payne
 * @copyright Copyright (c) 2025 rob040@users.github.com
 * @license This code is licensed under MIT license (see LICENSE.txt for details)
 */
#include <Arduino.h>
#include "Settings.h"

#define VERSION "3.8.0"  // software version

// Refresh main web page every x seconds. The mainpage has button to activate its auto-refresh
#define WEBPAGE_AUTOREFRESH   30

// DARK mode: Add button to main page to toggle webpage dark mode
#define WEBPAGE_DARKMODE

// matrix fillscreen clear color is 0
#define CLEARSCREEN  0


// declaring local prototypes

void setup();
void loop();
void displayScrollMessage(const String &msg);
void displayScrollErrorMessage(const String &msg, bool showOnce);
void processEveryMinute();
void processEverySecond();
String hourMinutes(bool isRefresh);
char secondsIndicator(bool isRefresh);
bool isPasswordSet();
bool credentialsOk();
bool authentication();
bool isSameOrigin();
bool authorizePage();
bool authorizeAction();
void handleSetup();
void handleSaveSetup();
void handleUpdatePage();
void handleUpdateUpload();
void handleUpdateDone();
void handleRestart();
void scheduleAction(int action);
void processPendingAction();
void handlePull();
void handleSaveMqtt();
void handleSaveConfig();
void handleSystemReset();
void handleForgetWifi();
void handleMqttConfigure();
void handleConfigure();
void handleDisplayToggle();
void getWeatherData();
bool isWeatherDataDue();
bool syncClock();
bool isClockSyncDue();
void webDisplayMessage(const String &message);
void redirectHome();
void redirectTo(const __FlashStringHelper *location);
void sendHeader(bool isMainPage = false);
void sendFooter();
void webDisplayWeatherData();
void onBoardLed(bool on);
void flashLED(int number, int delayTime);
String getTimeTillUpdate();
String getWindDirectionString(int windDirectionDegrees);

String getAirPressure();
String getAirPressureUnit();
String getAirPressureUnit(airPressureUnits_t apu);
String getAirPressureName(airPressureUnits_t apu);

String getWindSpeed(int decimals = 0);
String getWindSpeedUnit();
String getWindSpeedUnit(windSpeedUnits_t wsu);
String getWindSpeedName(windSpeedUnits_t wsu);

String getTemperature(int decimals = 0);
String getTemperatureLow(int decimals = 0);
String getTemperatureHigh(int decimals = 0);
String getTemperatureUnit();
String getTemperatureUnit(temperatureUnits_t tu);
String getTemperatureName(temperatureUnits_t tu);

int8_t getWifiQuality();
int getMinutesFromLastRefresh();
int getMinutesFromLastDisplayScroll();
const char * getDateTimeString(uint32_t timestamp);
void enableDisplay(bool enable);
void checkDisplay();
void checkRestart();
bool publishMqttStatus();
void writeConfiguration();
void readConfiguration();
void validateConfiguration();
void applyConfiguration();
void applyIntensity();
void saveTimeZoneOffset(int offset);
void loadTimeZoneOffset();
void scrollMessageSetup(const String &msg);
void scrollMessageNext();
void scrollMessageWait(const String &msg);
bool staticDisplaySetupSingle(const String &message);
void staticDisplaySetup(void);
void staticDisplayNext(void);
void centerPrint(const String &msg, bool extraStuff = false);
String EncodeHtmlSpecialChars(const char *msg);
String EncodeHtmlSpecialChars(const String &msg);
String EncodeUrlSpecialChars(const char *msg);

// LED font constants; the font is a 5x7 (actually 5x8) pixels in a 6x8 space
const int font_space = 1;  // dots between letters
const int font_width = 5 + font_space; // The font width is 5 pixels + font_space
int displayWidthChars; // number of characters that fit on display; will be set later according to number of cascaded modules
bool isUsImperial; // USA Imperial date format is determined from configuration: lang=EN & clock=12h & temp=F

// Matrix display object
Max72xxPanel matrix = Max72xxPanel(pinCS, 0, 0); // the number of tiles is set later in setup(), with matrix.begin()

// Time
int lastMinute;
int lastSecond;
//uint32_t proc1sLastTime;
uint32_t lastDisplayScrollTimestamp;
uint32_t lastRefreshDataTimestamp;
uint32_t lastMqttStatusPubTimestamp;
uint32_t firstTimeSync;
uint8_t ntpFailCount;
unsigned long ntpLastAttempt;      // millis() of last NTP request
bool isClockSyncRequested;         // NTP server was changed on the web page, handled in loop()
bool isWeatherRefreshRequested;    // web page request to get new weather data, handled in loop()
uint8_t weatherFailCount;          // number of successive failed weather requests
unsigned long weatherLastAttempt;  // millis() of last weather request

// Actions that are requested on the web page, executed in loop() after the web page response has been sent
enum pendingAction_e {
  ACTION_NONE,
  ACTION_RESTART,
  ACTION_FORGET_WIFI,
};
int pendingAction = ACTION_NONE;
unsigned long pendingActionTime;
bool displayOn = true;
bool isDisplayTimeNew;
bool isDisplayMessageNew;
bool isDisplayScrollErrorMsgNew;
bool isDisplayScrollErrorMsgOnce;
bool isQuietPeriod;
bool isQuietPeriodNoBlinkNoscroll;
//bool isMqttStatusPublishDone;
String displayTime;
String newMqttMessage; // received message that is waiting to be displayed
String displayScrollMessageStr;
String displayScrollErrorMsgStr;


// Scroll message variables
bool scrlBusy;
int scrlPixTotal;
int scrlPixIdx;
int scrlPixY;
int scrlMsgLen;
unsigned long scrlPixelLastTime;
String scrlMsg; // copy of scrolling message

//Static data display
String staticDisplay[8]; // allocate enough space for n messages, count # of staticDisplayIdx++ is code below. No runtime check!
bool isStaticDisplayNew;
bool isStaticDisplayBusy;
int staticDisplayIdx;
int staticDisplayIdxOut;
unsigned long staticDisplayLastTime;


// loop() FSM statemachine
enum loopState_e {
  lStateIdle,
  lStateScrollMsgPix,
  lStateScrollNewMqttMsgPix,
  lStateScrollErrMsgPix,
  lStateDispStaticMsg,
};
enum loopState_e loopState, lastState;

// Scheduler macro
// SCHEDULE_INTERVAL(unsigned long work_variable, int intervaltime_ms, function)
//   will call the function at regular time intervals, when included in loop().
#define SCHEDULE_INTERVAL(_var,_interval_ms,_func) { if((millis()-(_var))>(unsigned)(_interval_ms)){_var=millis();_func();}}
#define SCHEDULE_INTERVAL_START(_var,_delay) {_var=millis()-(_delay);}

// Weather Client
OpenWeatherMapClient weatherClient;

#if COMPILE_MQTT
// Mqtt Client
MqttClient mqttClient(MqttServer, MqttPort, MqttTopic, MqttAuthUser, MqttAuthPass);
#endif

ESP8266WebServer server(WEBSERVER_PORT);

void configModeCallback(WiFiManager* myWiFiManager);


static const char webHeaderHtml[] PROGMEM = "<!DOCTYPE HTML>"
  "<html><head>"
  "<title>Marquee LED matrix Clock</title>"
  "<meta charset='UTF-8'>"
  "<meta http-equiv='Content-Type' content='text/html; charset=UTF-8' />"
  "<meta name='viewport' content='width=device-width, initial-scale=1'>"
  "<meta name='description' content='Clock and Weather Marquee displaying time and current weather information on LED matrix display.'>"
  "<meta name='keywords' content='clock, LED matrix display, weather, marquee, information'>"
  "<link rel='stylesheet' href='https://www.w3schools.com/w3css/4/w3.css'>"
  "<link rel='stylesheet' href='https://www.w3schools.com/lib/w3-theme-$COLOR$.css'>"
  "<link rel='stylesheet' href='https://cdnjs.cloudflare.com/ajax/libs/font-awesome/5.8.1/css/all.min.css'>"
  "<link rel='icon' href='data:image/png;base64,iVBORw0KGgoAAAANSUhEUgAAABAAAAAQCAYAAAAf8/9hAAACJUlEQVQ4T2NkwAUcHFj0LKPegKQvHV8mwn"
  "DgwB9sShlDQ0OZbyk5bf0iIKWEouA/A+N/RkYVBgZGIOPfHSD1H1me58Ozexfv7fNmdEgrFrmpE/z6uZIlin5GIA9FB5r1kvePM0hdXisKMUA3+PUXAWkG9m8fcHiIC"
  "Sj+Dy73k0uAgefDUwZ1ZAO4Pr9meCVjwCD++CzOYAFJvJQ1ZhB9coHhO48og/oVJBew/frG8FjZhkHi4Rm8BryQN2GQvXuE4RcrF9SAYqAXFIJfww14RMAAOXQDoGHA"
  "+/4xw2dBWQbuTy/gLngvqgpmC76+DRf7yifBAFYrIIvqhZeyRgwsv38iOf8/g8ydw2D+ExVbIAmKFwj4w8oODKtz0EBsAHpBGBiNiqjRCFLI//IuAwMwAj6KKiMZDIo"
  "NJgZQNKLEwj9GFgbWHx8ZmP//Y/jKL8XwRkoHb7qAG2CbWrHkK5+4ENPfvwzfeEUYGP/9BaaHjww/eITwxgbHt/fA8Hr5jtE2rXLev38M8xkYOIEavuPVhC7JzMSYwG"
  "iXXm7H8BfofiD4xclbddMg2Fn50qaTXF/fVcE0cAAZ77iF2u7q+ZmrX1i7l+375zawHPP/P/CgtU2v1Lqt43fhHws7s/qZFZaH53adQrbRNrnM7KZJxHGmvz//ql7eZ"
  "HB4Zvs1kDzcAJu06kVPlawDhV5dX3G2rzgVm1+Mi3pnvxPTjJC+d3T9kVmtcSA1AN+w4BmrADV4AAAAAElFTkSuQmCC'>"
  "<style>"
    "body{"
      "font-family:Arial, sans-serif;"
      "font-size:16px;"
    "}"
    ".w3-button{"
      "border:none;"
      "border-radius:5px;"
      "cursor:pointer;"
    "}"
    ".w3-button:hover{"
      "background-color:#ccc;"
    "}"
    ".w3-small{margin:4px 0 4px;}"
    ".dark-mode{"
      "background-color:#333;"
      "color:#fff;"
    "}"
    ".dark-mode *{"
      "background-color:inherit;"
      "color:inherit;"
    "}"
    ".dark-mode .w3-theme{"
      "background-color:#444;"
    "}"
    ".dark-mode .w3-theme-d2{"
      "background-color:#555;"
    "}"
    ".dark-mode i{"
      "color:#fff;"
    "}"
  "</style>"
  "</head>\n"
"<body>\n"
  "<header class='w3-top w3-bar w3-theme'>"
  "<button class='w3-bar-item w3-button w3-xxxlarge w3-hover-theme' onclick='openSidebar()'>"
  "<i class='fas fa-bars'></i>"
  "</button>"
  "<h3 class='w3-bar-item'>Weather Marquee</h3>"
  ;
static const char webHeaderMainPage[] PROGMEM =
  "<div class='w3-right'>"
    #if defined (WEBPAGE_AUTOREFRESH) && (WEBPAGE_AUTOREFRESH > 0)
    "<button id='autorefresh-button' class='w3-button w3-small' onclick='toggleAutoRefresh()' title='toggle Auto Refresh Mode'>"
       "<i id='autorefresh-icon' class='fas fa-sync'></i>"
    "</button><br>"
    #endif
    #if defined (WEBPAGE_DARKMODE)
    "<button id='darkmode-button' class='w3-button w3-small' onclick='toggleDarkMode()' title='toggle Dark Mode '>"
       "<i id='darkmode-icon' class='fas fa-moon'></i>"
    "</button>"
    #endif
  "</div>"
;

static const char webBody1[] PROGMEM =
  "</header>\n"
  "<nav id='mySidebar' class='w3-sidebar w3-bar-block w3-card'>"
  "<div class='w3-container w3-theme-d2'>"
  "<span onclick='closeSidebar()' class='w3-button w3-display-topright w3-large'><i class='fas fa-times'></i></span>"
  "<div class='w3-left'><img src='http://openweathermap.org/img/w/$ICO$.png' alt='$IDES$'></div>"
  "<div class='w3-padding'>Menu</div></div>";

static const char webBody2[] PROGMEM =
  "</nav>\n"
  "<script>"
  "function openSidebar(){document.getElementById('mySidebar').style.display='block'}"
  "function closeSidebar(){document.getElementById('mySidebar').style.display='none'}"
  "closeSidebar();"
  #if defined (WEBPAGE_DARKMODE)
  "function restoreDarkMode(){const darkModeEnabled=localStorage.getItem('darkModeEnabled')==='true';"
  "if(darkModeEnabled){document.body.classList.add('dark-mode');}}"
  "restoreDarkMode();"
  #endif
  "</script>\n"
  "<div class='w3-container w3-large' style='margin-top:88px'>\n";

static const char webBody2MainPage[] PROGMEM =
  "<script>"
  #if defined (WEBPAGE_AUTOREFRESH) && (WEBPAGE_AUTOREFRESH > 0)
  "var intervaltimer=0;"
  "function refreshPage(){if(document.getElementById('mySidebar').style.display==='none')window.location.reload();}"
  "function toggleAutoRefresh(){const autoRefreshEnabled=localStorage.getItem('autoRefreshEnabled')==='true';"
  "const newState=!autoRefreshEnabled;localStorage.setItem('autoRefreshEnabled',newState);updateAutoRefreshButton(newState);"
  "if(newState){startAutoRefresh();}else{stopAutoRefresh();}}"
  "function updateAutoRefreshButton(enabled){const autoRefreshIcon=document.getElementById('autorefresh-icon');"
  "if(enabled){autoRefreshIcon.classList.add('fa-spin');}else{autoRefreshIcon.classList.remove('fa-spin');}}"
  "function stopAutoRefresh(){clearInterval(intervaltimer);}"
  "function startAutoRefresh(){intervaltimer=setInterval(refreshPage," __STRINGIZE(WEBPAGE_AUTOREFRESH) "*1000);}"
  "function initAutoRefresh(){const autoRefreshEnabled=localStorage.getItem('autoRefreshEnabled')==='true';"
  "if(autoRefreshEnabled){startAutoRefresh();updateAutoRefreshButton(true);}"
  "else{stopAutoRefresh();updateAutoRefreshButton(false);}}"
  "initAutoRefresh();"
  #endif
  #if defined (WEBPAGE_DARKMODE)
  "function toggleDarkMode(){const darkModeEnabled=localStorage.getItem('darkModeEnabled')==='true';"
  "const newState=!darkModeEnabled;localStorage.setItem('darkModeEnabled',newState);updateDarkModeButton(newState);"
  "document.body.classList.toggle('dark-mode',newState);}"
  "function updateDarkModeButton(enabled){const darkModeIcon=document.getElementById('darkmode-icon');"
  "if(enabled){darkModeIcon.classList.replace('fa-moon','fa-sun');}"
  "else{darkModeIcon.classList.replace('fa-sun','fa-moon');}}"
  "function initDarkMode(){const darkModeEnabled=localStorage.getItem('darkModeEnabled')==='true';"
  "if(darkModeEnabled){document.body.classList.add('dark-mode');updateDarkModeButton(true);}"
  "else{updateDarkModeButton(false);}}"
  "initDarkMode();"
  #endif
  "</script>\n";

static const char webFooterHtml[] PROGMEM = "<br><br><br>"
  "</div>\n"
  "<footer class='w3-container w3-bottom w3-theme'>"
  "<i class='far fa-paper-plane'></i> Version: " VERSION " build " __DATE__ " " __TIME__ "<br>"
  "<i class='far fa-clock'></i> Next Data Update: $UPD$ <br>"
  "<i class='fas fa-rss'></i> Signal Strength: $RSSI$%"
  "</footer>\n"
  "</body></html>\n";

static const char webActions1[] PROGMEM =
  "<a class='w3-bar-item w3-button' href='/'><i class='fas fa-home'></i> Home</a>"
  "<a class='w3-bar-item w3-button' href='/configure'><i class='fas fa-cog'></i> Configure</a>"
  #if COMPILE_MQTT
  "<a class='w3-bar-item w3-button' href='/configuremqtt'><i class='fas fa-network-wired'></i> MQTT</a>"
  #endif
  "<form method='post' action='/pull'><button class='w3-bar-item w3-button' type='submit'><i class='fas fa-cloud-download-alt'></i> Refresh Data</button></form>"
  "<form method='post' action='/displayToggle'><button class='w3-bar-item w3-button' type='submit'>";

static const char webActions2_ON[] PROGMEM =
  "<i class='fas fa-eye-slash'></i> Turn Display OFF";
static const char webActions2_OFF[] PROGMEM =
  "<i class='fas fa-eye'></i> Turn Display ON";

static const char webActions3[] PROGMEM =
  "</button></form>"
  "<form method='post' action='/systemreset' onsubmit='return confirm(\"Do you want to reset all settings to default? This includes the password.\")'><button class='w3-bar-item w3-button' type='submit'><i class='fas fa-undo'></i> Reset Settings</button></form>"
  "<form method='post' action='/forgetwifi' onsubmit='return confirm(\"Do you want to forget the WiFi connection?\")'><button class='w3-bar-item w3-button' type='submit'><i class='fas fa-wifi'></i> Forget WiFi</button></form>"
  "<form method='post' action='/restart'><button class='w3-bar-item w3-button' type='submit'><i class='fas fa-sync'></i> Restart</button></form>"
  "<a class='w3-bar-item w3-button' href='/update'><i class='fas fa-wrench'></i> Firmware Update</a>"
  "<a class='w3-bar-item w3-button' href='https://github.com/rob040/LEDmatrixClock' target='_blank'><i class='fas fa-question-circle'></i> About</a>";

static const char webChangeForm1[] PROGMEM =
  "<form class='w3-container' action='/saveconfig' method='post'><h2>Configure:</h2>"
  "<fieldset><legend>OpenWeatherMap configuration</legend>"
  "<label>OpenWeatherMap API Key (get free access from <a href='https://openweathermap.org/price#freeaccess' target='_BLANK'>openweathermap.org</a>)</label>"
  "<input class='w3-input w3-border' type='text' name='openWeatherMapApiKey' value='%OWMKEY%' maxlength='40'>"
  "<p><label>Geo Location "
  "<small>Enter one of `City-name,2-letter-country-code` OR `City-ID` OR GPS `Latitude,Longitude`</small> "
  "(<a href='http://openweathermap.org/find' target='_BLANK'><i class='fas fa-search'></i> Search for Geo Location</a>) </label>"
  "<input class='w3-input w3-border' type='text' name='gloc' value='%GLOC%' maxlength='40'>"
  "<label>%CTYNM%</label></p>"
  "<p><input name='owmhttps' class='w3-check' type='checkbox' %HTTPS_CB%> Use encrypted connection (HTTPS) for weather requests</p>"
  "</fieldset>\n"
  "<fieldset><legend>Time</legend>"
  "<p><label>NTP Server hostname <small>(e.g. pool.ntp.org, time.cloudflare.com, time1.google.com)</small></label>"
  "<input class='w3-input w3-border' type='text' name='ntpServer' value='%NTPSVR%' maxlength='63'></p>"
  "<p><label>Time zone <small>Leave empty to use the time zone of the weather location, or enter a POSIX time zone, "
  "e.g. CET-1CEST,M3.5.0,M10.5.0/3 (Central Europe), GMT0BST,M3.5.0/1,M10.5.0 (UK), EST5EDT,M3.2.0,M11.1.0 (US Eastern)</small></label>"
  "<input class='w3-input w3-border' type='text' name='timezone' value='%TZ%' maxlength='47'></p>"
  "</fieldset>\n"
  "<fieldset><legend>Display weather data options</legend>"
  "<p><input name='showtemp' class='w3-check' type='checkbox' %TEMP_CB%> Display Temperature</p>"
  "<p><input name='showdate' class='w3-check' type='checkbox' %DATE_CB%> Display Date</p>"
  "<p><input name='showcity' class='w3-check' type='checkbox' %CITY_CB%> Display City Name</p>"
  "<p><input name='showhighlow' class='w3-check' type='checkbox' %HILO_CB%> Display Current High/Low Temperatures</p>"
  "<p><input name='showcondition' class='w3-check' type='checkbox' %COND_CB%> Display Weather Condition</p>"
  "<p><input name='showhumidity' class='w3-check' type='checkbox' %HUM_CB%> Display Humidity</p>"
  "<p><input name='showwind' class='w3-check' type='checkbox' %WIND_CB%> Display Wind</p>"
  "<p><input name='showpressure' class='w3-check' type='checkbox' %PRES_CB%> Display Barometric Pressure</p>"
  "</fieldset>\n"
  "<fieldset><legend>LED Display scrolling message</legend>"
  "<p><label>Marquee Message (up to 80 chars)</label><input class='w3-input w3-border' type='text' name='marqueeMsg' value='%MSG%' maxlength='80'></p>"
  "</fieldset>\n";

static const char webChangeForm2[] PROGMEM =
  "<fieldset><legend>Data Display settings</legend>"
  "<p><label>Display Language</label> <select class='w3-option w3-padding' name='lang'>%LANG_OPT%</select></p>"
  //"<p><label>Date format</label> <select class='w3-option w3-padding' name='datefmt'>%DF_OPT%</select></p>"
  "<p><label>Temperature unit</label> <select class='w3-option w3-padding' name='tempfmt'>%TF_OPT%</select></p>"
  "<p><label>Wind Speed unit</label> <select class='w3-option w3-padding' name='windfmt'>%WF_OPT%</select></p>"
  "<p><label>Air pressure unit</label> <select class='w3-option w3-padding' name='presfmt'>%PF_OPT%</select></p>"
  // title='Any selected Display Scrolling Data is shown in short form without movement (scroll) when fitting within display width.'
  "<p><input name='statdisp' class='w3-check' type='checkbox' %STATDISP_CB%> Do not scroll weather data display</p>"
  //"<p><input name='metric' class='w3-check' type='checkbox' %METRIC_CB%> Use Metric units (Celsius,kmh,mBar); Unchecked: use Imperial units (Farenheid,mph,inHg)</p>"

  "<p><input name='is24hour' class='w3-check' type='checkbox' %24HR_CB%> Use 24 Hour Clock; Unchecked: use 12 Hour clock</p>"
  "<p><input name='isPM' class='w3-check' type='checkbox' %PM_CB%> Show PM indicator on 12 Hour clock</p>"
  "<p><input name='flashseconds' class='w3-check' type='checkbox' %FLASH_CB%> Blink \":\" in the time</p>"
  "</fieldset>\n"
  "<fieldset><legend>LED Display Quiet Times</legend>"
  "<p><label>Quiet time mode &nbsp;&nbsp;&nbsp;</label> <select class='w3-option w3-padding' name='qtmode'>%QTM_OPT%</select></p>"
  "<p><label>Quiet time dimlevel </label><input class='w3-border' name='qtlvl' type='number' min='0' max='15' value='%QTDIM%'></p>"
  "<p><label>Start quiet Time &nbsp;</label><input name='qtstrt' type='time' value='%QTST%'></p>"
  "<p><label>End quiet Time &nbsp;&nbsp;</label><input name='qtend' type='time' value='%QTEND%'></p>"
  "</fieldset>\n"
  "<fieldset><legend>LED Display settings</legend>"
  "<p>Display Brightness <input class='w3-border' name='ledintensity' type='number' min='0' max='15' value='%INTY_OPT%'></p>"
  "<p>Display Width (in 8x8 pixel tiles) <input class='w3-border' name='displaywidth' type='number' min='4' max='32' value='%DTW_OPT%'></p>"
  "<p>Display Format for &ge; 8 tiles <select class='w3-option w3-padding' name='wideclockformat' title='Format options for Display with 8 or more tiles' $WCLKDIS$>%WCLK_OPT%</select></p>"
  "<p>Display Scroll Speed <select class='w3-option w3-padding' name='scrollspeed'>%SCRL_OPT%</select></p>"
  "<p>Display Scrolling Data interval <input class='w3-border' name='refreshDisplay' type='number' min='1' max='10' value='%RFSH_DISP%'> (minutes)</p>"
  "<p>Data Refresh interval <select class='w3-option w3-padding' name='refresh'>%RFSH_OPT%</select> (minutes)</p>"
  "<p><input name='sysled' class='w3-check' type='checkbox' %SYSLED_CB%> Flash System LED on WiFi activity</p>"
  "</fieldset>\n";

static const char webChangeForm3[] PROGMEM =
  "<fieldset><legend>Web page settings</legend>"
  "<p>Theme Color <select class='w3-option w3-padding' name='theme'>%THEME_OPT%</select></p>"
  "<p><input name='isBasicAuth' class='w3-check' type='checkbox' %AUTH_CB%> Use Security Credentials for Configuration Changes</p>"
  "<p><label>Configure User ID (for this web interface)</label><input class='w3-input w3-border' type='text' name='userid' value='%CFGUID%' maxlength='20' autocomplete='off'></p>"
  "<p><label>New Password (for this web interface and for firmware updates, 8 to 31 characters; leave empty to keep the current password)</label>"
  "<input class='w3-input w3-border' type='password' name='stationpassword' minlength='8' maxlength='31' autocomplete='new-password'></p>"
  // mDNS hostname; change will cause reboot, zerolength returns to default hostname, XXXXXX will be replaced by last 6 digits of MAC, max 24 chars
  "<p><label>mDNS hostname (http://&lt;hostname&gt;.local/)</label><input class='w3-input w3-border' type='text' value='%CFGHN%' maxlength='24' pattern='[A-Za-z0-9\\-]*' title='letters, digits and hyphen' name='hostname'></p>"
  "</fieldset>\n"
  "<br><button class='w3-button w3-block w3-green w3-section w3-padding' type='submit'>Save</button></form>"
  "<script>function isNumberKey(e){var h=e.which?e.which:event.keyCode;return!(h>31&&(h<48||h>57))}</script>";

#if COMPILE_MQTT
static const char webMQTTform[] PROGMEM =
  "<form class='w3-container' action='/savemqtt' method='post'><h2>MQTT Configuration:</h2>"
  "<p><input name='displaymqtt' class='w3-check' type='checkbox' %MQTT_CB%> Enable MQTT</p>"
  "<label>MQTT Address (do not include http://)</label><input class='w3-input w3-border' type='text' name='mqttAddress' id='mqttAddress' value='%MQTT_ADR%' maxlength='60'>"
  "<label>MQTT Port</label><input class='w3-input w3-border' type='text' name='mqttPort' id='mqttPort' value='%MQTT_PRT%' maxlength='5'  onkeypress='return isNumberKey(event)'>"
  "<label>MQTT Topic</label><input class='w3-input w3-border' type='text' name='mqttTopic' id='mqttTopic' value='%MQTT_TOP%' maxlength='64'>"
  "<label>MQTT server User (leave empty when not required) </label><input class='w3-input w3-border' type='text' name='mqttUser' value='%MQTT_USR%' maxlength='20'>"
  "<label>MQTT server Password (leave empty to keep the current password; it is removed when the User is empty)</label>"
  "<input class='w3-input w3-border' type='password' name='mqttPass' maxlength='63' autocomplete='new-password'>"
  "<button class='w3-button w3-block w3-green w3-section w3-padding' type='submit'>Save</button></form>"
  "<script>function isNumberKey(e){var h=e.which?e.which:event.keyCode;return!(h>31&&(h<48||h>57))}</script>";
#endif

// Shown until the user has set a password
static const char webSetupForm[] PROGMEM =
  "<form class='w3-container' action='/setup' method='post'><h2>Set a password</h2>"
  "<p>Please choose a password to protect this clock. It is needed to change settings and to update the firmware.</p>"
  "<p><label>User ID</label><input class='w3-input w3-border' type='text' name='userid' value='%CFGUID%' maxlength='20'></p>"
  "<p><label>Password (8 to 31 characters)</label>"
  "<input class='w3-input w3-border' type='password' name='password' minlength='8' maxlength='31' required autocomplete='new-password'></p>"
  "<p><label>Repeat password</label>"
  "<input class='w3-input w3-border' type='password' name='password2' minlength='8' maxlength='31' required autocomplete='new-password'></p>"
  "<button class='w3-button w3-block w3-green w3-section w3-padding' type='submit'>Save</button></form>";

static const char webUpdateForm[] PROGMEM =
  "<h2>Firmware Update</h2>"
  "<form method='post' action='/update' enctype='multipart/form-data'><p>Firmware:<br>"
  "<input type='file' accept='.bin,.bin.gz' name='firmware' required> <input type='submit' value='Update Firmware'></p></form>"
  "<form method='post' action='/update' enctype='multipart/form-data'><p>FileSystem (this erases all settings):<br>"
  "<input type='file' accept='.bin,.bin.gz' name='filesystem' required> <input type='submit' value='Update FileSystem'></p></form>";

static const char webRestartMessage[] PROGMEM =
  " The clock is restarting...</p><script>setTimeout(function(){location.href='/';},20000);</script>";

static const char webColorThemes[] PROGMEM =
  "<option>red</option>"
  "<option>pink</option>"
  "<option>purple</option>"
  "<option>deep-purple</option>"
  "<option>indigo</option>"
  "<option>blue</option>"
  "<option>light-blue</option>"
  "<option>cyan</option>"
  "<option>teal</option>"
  "<option>green</option>"
  "<option>light-green</option>"
  "<option>lime</option>"
  "<option>khaki</option>"
  "<option>yellow</option>"
  "<option>amber</option>"
  "<option>orange</option>"
  "<option>deep-orange</option>"
  "<option>blue-grey</option>"
  "<option>brown</option>"
  "<option>grey</option>"
  "<option>dark-grey</option>"
  "<option>black</option>"
  "<option>w3schools</option>";



void setup() {
  Serial.begin(115200);
  FS.begin();
  // uncomment for testing, comment for release!
  //FS.remove(CONFIG);
  delay(10);

  // Initialize digital pin for LED
  pinMode(LED_ONBOARD, OUTPUT);

  //New Line to clear from start garbage
  Serial.println();

  readConfiguration();

  Serial.printf_P(PSTR("LED Display tiles wide: %d\n"), displayWidth);
  // initialize display
  matrix.begin(displayWidth, displayHeight);
  matrix.setIntensity(0); // Use a value between 0 and 15 for brightness
  matrix.cp437(true); // use true CP437 (IBM-PC) character font

  int maxPos = displayWidth * displayHeight;
  for (int i = 0; i < maxPos; i++) {
    matrix.setRotation(i, ledRotation);
    matrix.setPosition(i, maxPos - i - 1, 0);
  }

  Serial.println(F("matrix created"));
  matrix.fillScreen(CLEARSCREEN);
  String hello = utf8ToCP437(getTranslationStr(TR_HELLO));
  centerPrint(hello);
  // welcome continued later

#ifdef BUZZER_PIN
  tone(BUZZER_PIN, 415, 500);
  delay(500 * 1.3);
  tone(BUZZER_PIN, 466, 500);
  delay(500 * 1.3);
  tone(BUZZER_PIN, 370, 1000);
  delay(1000 * 1.3);
  noTone(BUZZER_PIN);
#endif

  // WiFiManager
  //Local initialization. Once its business is done, there is no need to keep it around
  WiFiManager wifiManager;

  // Uncomment for testing wifi manager
  //wifiManager.resetSettings();

  wifiManager.setAPCallback(configModeCallback);

  // default hostname for mDNS web access is http://CLOCK-XXXXXX.local, Where XXXXXX is last 3 bytes of MAC address
  if (hostname == "") hostname = AP_HOSTNAME_BASE "XXXXXX";
  if (hostname.endsWith(F("XXXXXX"))) hostname.replace(F("XXXXXX"), String(ESP.getChipId(), HEX));
  hostname.toUpperCase();
  // hostname shall not be longer than 24 chars
  hostname.remove(24);
  Serial.printf_P(PSTR("Device Hostname: %s\n"), hostname.c_str());
  WiFi.hostname(hostname.c_str());

  if (!wifiManager.autoConnect((const char *)hostname.c_str())) {
    delay(3000);
    WiFi.disconnect(true);
    ESP.reset();
    delay(5000);
  }

  // print the received signal strength:
  Serial.printf_P(PSTR("Signal Strength (RSSI): %d%%\n"), getWifiQuality());

  // OTA always needs a password; it stays disabled until the user has set one
  if (isOTAenabled && ((OTA_Password != "") || isPasswordSet())) {
    ArduinoOTA.onStart([]() {
      Serial.println(F("Start OTA"));
    });
    ArduinoOTA.onEnd([]() {
      Serial.println(F("\nEnd OTA"));
    });
    ArduinoOTA.onProgress([](unsigned int progress, unsigned int total) {
      Serial.printf_P(PSTR("Progress: %u%%\r"), (progress / (total / 100)));
    });
    ArduinoOTA.onError([](ota_error_t error) {
      Serial.printf_P(PSTR("OTA Error[%u]: "), error);
      if (error == OTA_AUTH_ERROR) Serial.println(F("Auth Failed"));
      else if (error == OTA_BEGIN_ERROR) Serial.println(F("Begin Failed"));
      else if (error == OTA_CONNECT_ERROR) Serial.println(F("Connect Failed"));
      else if (error == OTA_RECEIVE_ERROR) Serial.println(F("Receive Failed"));
      else if (error == OTA_END_ERROR) Serial.println(F("End Failed"));
    });
    ArduinoOTA.setHostname((const char *)hostname.c_str());
    // NOTE: ArduinoOTA only accepts the password before begin(); changing the web password causes a restart
    ArduinoOTA.setPassword((OTA_Password != "") ? OTA_Password.c_str() : www_password);
    ArduinoOTA.begin();
  }

  {
    // Continue welcome 'hello' for 4.5 to 6 seconds
    centerPrint(hello);
    for (int inx = 0; inx <= 15; inx++) {
      matrix.setIntensity(inx);
      delay(100);
    }
    delay(200);
    for (int inx = 15; inx >= 0; inx--) {
      matrix.setIntensity(inx);
      delay(90);
    }
    delay(400);
    for (int inx = 0; inx <= displayIntensity; inx++) {
      matrix.setIntensity(inx);
      delay(100);
    }
    delay(800);
  }
  matrix.setIntensity(displayIntensity);

  if (isWebserverEnabled) {
    // Pages are GET, everything that changes something is POST
    server.on("/", HTTP_GET, webDisplayWeatherData);
    server.on("/setup", HTTP_GET, handleSetup);
    server.on("/setup", HTTP_POST, handleSaveSetup);
    server.on("/configure", HTTP_GET, handleConfigure);
    server.on("/saveconfig", HTTP_POST, handleSaveConfig);
    #if COMPILE_MQTT
    server.on("/configuremqtt", HTTP_GET, handleMqttConfigure);
    server.on("/savemqtt", HTTP_POST, handleSaveMqtt);
    #endif
    server.on("/pull", HTTP_POST, handlePull);
    server.on("/displayToggle", HTTP_POST, handleDisplayToggle);
    server.on("/systemreset", HTTP_POST, handleSystemReset);
    server.on("/forgetwifi", HTTP_POST, handleForgetWifi);
    server.on("/restart", HTTP_POST, handleRestart);
    server.on("/update", HTTP_GET, handleUpdatePage);
    server.on("/update", HTTP_POST, handleUpdateDone, handleUpdateUpload);
    server.onNotFound(redirectHome);
    server.collectHeaders("Origin", "Referer"); // needed by isSameOrigin()
    // Start the server
    server.begin();

    Serial.println((WiFi.status() == WL_CONNECTED) ? F("Server started") : F("Server started but NO WIFI"));
    int orgDisplayScrollSpeed = displayScrollSpeed;
    displayScrollSpeed = 35; // slow scroll long messages below

    {
      // Show product version, my IP address and the WiFi SSID I am connected to
      // "v3.8.0  Connected to WiFi AP xxxx  Connect to  http://CLOCK-XXXXXX.local  IP: 192.168.0.1"
      String msg = getTranslationStr(TR_CONNECTEDWIFI);
      msg.replace(F("%s"), WiFi.SSID());
      msg = String(F("v" VERSION "  ")) + msg + F(" http://") + hostname + F(".local  IP: ") + WiFi.localIP().toString();
      Serial.println(msg);
      scrollMessageWait(msg);

      // Start NTP time synchronization
      timeNTPsetup();
      loadTimeZoneOffset();
      syncClock();
      displayOn = false; // do not change display
      // try to get weather data at startup, if fails, will retry in loop() every minute
      getWeatherData();
      displayOn = true; // restore display state
      if (weatherClient.getWeatherDataValid()) {
        Serial.println(F("Weather data retrieved at startup"));
      } else {
        Serial.println(F("Failed to get weather data at startup"));
      }
    }
    // restore original scroll speed
    displayScrollSpeed = orgDisplayScrollSpeed;

  } else {
    // webserver disabled (not possible runtime; compiletime constant, see top of this file )
    #if 0 // for testing without webserver
    String msg = F("Web Interface is Disabled");
    Serial.println(msg);
    scrollMessageWait(msg);
    #endif
  }
  SCHEDULE_INTERVAL_START(scrlPixelLastTime, 2000);
  flashLED(1, 500);
}

#ifndef DEBUG
#define DEBUG 0
#endif
#define LOOP_DEBUG DEBUG
//************************************************************
// Main Loop
//************************************************************
void loop() {
  #if LOOP_DEBUG
  static int scrlBusyCnt = 0;
  #endif // LOOP_DEBUG

  if (lastSecond != second()) {
    lastSecond = second();

    {
      if (!scrlBusy) {
        #if LOOP_DEBUG
        uint32_t t = millis();
        if (scrlBusyCnt != 0) {
          Serial.printf_P(PSTR("scroll busy for %d s\n"), scrlBusyCnt);
        }
        scrlBusyCnt = 0;
        #endif // LOOP_DEBUG

        processEverySecond();

        #if LOOP_DEBUG
        t = millis() - t;
        if (t > 100) Serial.printf_P(PSTR("proc1s took %u ms\n"), t);
        #endif // LOOP_DEBUG

        if (lastMinute != minute()) {
          lastMinute = minute();
          #if LOOP_DEBUG
          t = millis();
          #endif // LOOP_DEBUG

          processEveryMinute();

          #if LOOP_DEBUG
          t = millis() - t;
          if (t > 100) Serial.printf_P(PSTR("proc1m took %u ms\n"), t);
          #endif // LOOP_DEBUG
        }
      }
      #if LOOP_DEBUG
      else {
        if ((++scrlBusyCnt % 60) == 0) { // every 60 seconds
          Serial.printf_P(PSTR("scroll long busy %d s\n"), scrlBusyCnt);
        }
      }
      #endif // LOOP_DEBUG
    }
  }
  //SCHEDULE_INTERVAL(proc1sLastTime, 1000, processEverySecond);

  SCHEDULE_INTERVAL(scrlPixelLastTime, displayScrollSpeed, scrollMessageNext);

  SCHEDULE_INTERVAL(staticDisplayLastTime, staticDisplayTime, staticDisplayNext);

  if (loopState != lastState) {
    #if LOOP_DEBUG
      Serial.printf_P(PSTR("[%u] loopstate %d -> %d\n"), millis()&0xFFFF, lastState, loopState);
    #endif
    lastState = loopState;
  }
  switch (loopState) {
  default:
  case lStateIdle: // Idle: Show time on display, when ON
    if (displayOn) {
      if (isDisplayScrollErrorMsgNew) {
        scrollMessageSetup(displayScrollErrorMsgStr);
        if (isDisplayScrollErrorMsgOnce) {
          isDisplayScrollErrorMsgNew = false;
          isDisplayScrollErrorMsgOnce = false;
        }
        loopState = lStateScrollErrMsgPix;
      } else
      if (newMqttMessage.length() > 0) {
        // if static display mode enabled and message length fits screen
        if (staticDisplaySetupSingle(newMqttMessage)) {
          newMqttMessage.clear();
          loopState = lStateDispStaticMsg;
        } else {
          scrollMessageSetup(newMqttMessage);
          newMqttMessage.clear();
          loopState = lStateScrollNewMqttMsgPix;
        }
      } else
      if (isDisplayMessageNew) {
        scrollMessageSetup(displayScrollMessageStr);
        isDisplayMessageNew = false;
        loopState = lStateScrollMsgPix;
      } else
      if (isStaticDisplayNew) {
        staticDisplaySetup();
        loopState = lStateDispStaticMsg;
      } else
      if (isDisplayTimeNew) {
        isDisplayTimeNew = false;
        matrix.fillScreen(CLEARSCREEN);
        centerPrint(displayTime, true);
      }
    }
    break;
  case lStateScrollMsgPix:
      if (!scrlBusy) loopState = lStateIdle;
      break;
  case lStateScrollNewMqttMsgPix:
      if (!scrlBusy) loopState = lStateIdle;
      break;
  case lStateScrollErrMsgPix:
      if (!scrlBusy) loopState = lStateIdle;
      break;
  case lStateDispStaticMsg:
      if (!isStaticDisplayNew)  loopState = lStateIdle;
      break;
  }
  if (loopState != lastState) {
    #if LOOP_DEBUG
      Serial.printf_P(PSTR("[%u] loopstate -> %d\n"), millis()&0xFFFF, loopState);
    #endif
  }


  if (isWebserverEnabled) {
    server.handleClient();
  }
  if (isOTAenabled) {
    ArduinoOTA.handle(); // does nothing when OTA was not started
  }

  #if COMPILE_MQTT
  if (isMqttEnabled) {
    // Called on every pass, also during scrolling, to keep the connection alive.
    // Making a connection may take a few seconds: only do that when the display is not moving.
    mqttClient.loop(!scrlBusy && (loopState == lStateIdle) && (WiFi.status() == WL_CONNECTED));
    if (!displayOn) {
      // messages received while the display is off are not kept (the last one is still repeated later)
      newMqttMessage.clear();
      while (mqttClient.getNewMqttMessage(newMqttMessage)) newMqttMessage.clear();
    } else if (newMqttMessage.length() == 0) {
      // only get the next message when the previous one was displayed
      mqttClient.getNewMqttMessage(newMqttMessage);
    }
  }
  #endif

  if (!scrlBusy && (loopState == lStateIdle)) {
    if (isClockSyncRequested) syncClock();
    if (isWeatherRefreshRequested) getWeatherData();
  }

  processPendingAction();
}

void displayScrollMessage(const String &msg)
{
  displayScrollMessageStr = msg;
  isDisplayMessageNew = true;
}

void displayScrollErrorMessage(const String &msg, bool showOnce)
{
  Serial.printf_P(PSTR("setDispERRmsg: %s\n"), msg.c_str());
  displayScrollErrorMsgStr = msg;
  isDisplayScrollErrorMsgNew = true;
  isDisplayScrollErrorMsgOnce = showOnce;
}

// This is called every minute, synchronized with the internal clock minute change
void processEveryMinute()
{

    // Follow daylight saving changes when the time zone is set manually
    updateManualTimeZone();

    // Synchronize the clock, independent of the weather data
    if (isClockSyncDue()) {
      syncClock();
    }

    // Get some Weather Data to serve
    if (isWeatherDataDue()) {
      getWeatherData();
    }

    if (weatherClient.getWeatherDataValid() &&
       (weatherClient.getErrorMessage().length() == 0) &&
       ((uint32_t)now() > TIME_VALID_MIN) &&
       ((uint32_t)now() - lastMqttStatusPubTimestamp) >= 60*60 )
    {
      // Check display state after weather data update
      checkDisplay();

      // publish status at least every hour, when everything else is stable
      if (publishMqttStatus()) {
        Serial.println(F("MQTT status published"));
        lastMqttStatusPubTimestamp = now();
      }
    }

    // Check to see if we need to Scroll some Data; the weather parts are skipped when there is no valid weather data
    if (displayOn &&
        (getMinutesFromLastDisplayScroll() >= displayScrollingInterval))
    {
      const bool isWeatherValid = weatherClient.getWeatherDataValid();
      String msg = " ";
      String temperature = getTemperature();
      String weatherDescription = weatherClient.getWeatherDescription();
      weatherDescription.toUpperCase();
      staticDisplayIdx = 0;

      if (showDate && ((uint32_t)now() > TIME_VALID_MIN)) {
        if (!isStaticDisplay) {
          msg += getLocaleLongDateStr(now(), language_id, true, true, isUsImperial) + "  ";
        } else {
          if (isUsImperial) {
            staticDisplay[staticDisplayIdx] = zeroPad(month()) + "/" + zeroPad(day());
          } else {
            staticDisplay[staticDisplayIdx] = zeroPad(day()) + "/" + zeroPad(month());
          }
          staticDisplayIdx++;
        }
      }
      if (isWeatherValid && showCity && !isStaticDisplay) {
        msg += weatherClient.getCity() + "  ";
      }
      if (isWeatherValid && showTemperature) {
        if (!isStaticDisplay) {
          Serial.printf_P(PSTR("Temp: %s %s @ %s\n"), temperature.c_str(), getTemperatureUnit().c_str(), displayTime.c_str());

          if (language_id != LANG_MIN)
            msg += getTranslationStr(TR_TEMPERATURE) + ':';
          msg += temperature + getTemperatureUnit() + "  ";
        } else {
          staticDisplay[staticDisplayIdx] = temperature + utf8ToCP437(getTemperatureUnit());
          staticDisplayIdx++;
        }
      }

      // show high/low temperature
      if (isWeatherValid && showHighLow && !isStaticDisplay) {
        if (language_id != LANG_MIN)
          msg += getTranslationStr(TR_HIGHLOW) + ':';
        msg += getTemperatureHigh();
        msg += '/';
        msg += getTemperatureLow();
        msg += "  ";
      }
      if (isWeatherValid && showCondition && !isStaticDisplay) {
        msg += weatherDescription + "  ";
      }
      if (isWeatherValid && showHumidity) {
        if (!isStaticDisplay) {
          if (language_id != LANG_MIN)
            msg += getTranslationStr(TR_HUMIDITY) + ':';
          msg += String(weatherClient.getHumidity()) + "%  ";
        } else {
          staticDisplay[staticDisplayIdx] = String(weatherClient.getHumidity()) + ((displayWidth>=6)?"%RH":"%");
          staticDisplayIdx++;
        }
      }
      if (isWeatherValid && showWind) {
        if (!isStaticDisplay) {
          //msg += F("Wind:")
          if (language_id != LANG_MIN)
            msg += getTranslationStr(TR_WIND) + ':';
          msg += getWindDirectionString(weatherClient.getWindDirection()) + ' ';
          msg += getWindSpeed() + getWindSpeedUnit() + "  ";
        } else {
          // 4 tile display can fit up to "99kmh"
          staticDisplay[staticDisplayIdx] = getWindSpeed() + getWindSpeedUnit();
          staticDisplayIdx++;
        }
      }
      if (isWeatherValid && showPressure) {
        if (!isStaticDisplay) {
          //msg += F("Pressure:")
          if (language_id != LANG_MIN)
            msg += getTranslationStr(TR_PRESSURE) + ':';
          msg += getAirPressure();
          msg += getAirPressureUnit();
          msg += "  ";
        } else {
          // 4 tile display can just fit "999mb", ie. low pressure, Imperial inHg will only fit on 8 tiles
          staticDisplay[staticDisplayIdx] = getAirPressure() + getAirPressureUnit();
          if ((int)staticDisplay[staticDisplayIdx].length() > displayWidthChars) {
            // does not fit on screen: try the value without unit
            staticDisplay[staticDisplayIdx] = getAirPressure();
          }
          staticDisplayIdx++;
        }
      }
      if (marqueeMessage.length() > 0) {
        msg += marqueeMessage + "  ";
      }

      #if COMPILE_MQTT
      if (isMqttEnabled) {
        char * mqttmsg = mqttClient.getLastMqttMessage();
        if (strlen(mqttmsg)> 0) {
          if (isStaticDisplay)
          {
            String staticMsg = utf8ToCP437(mqttmsg);
            if ((int)staticMsg.length() <= displayWidthChars) {
              // only show mqtt message in static display mode when it fits on screen
              staticDisplay[staticDisplayIdx] = staticMsg;
              staticDisplayIdx++;
            }
          } else {
            // add mqtt message to scrolling message
            msg += mqttmsg;
          }
        }
      }
      #endif

      if (isStaticDisplay) {
        if (staticDisplayIdx != 0) {
          isStaticDisplayNew = true;
          staticDisplayIdxOut = 0;
        }
      }

      if ((msg.length() > 3) && !isQuietPeriodNoBlinkNoscroll) {
        displayScrollMessage(msg);
        lastDisplayScrollTimestamp = now();
      }
    }

}

void processEverySecond()
{

  checkRestart(); // check if a restart was scheduled

  checkDisplay(); // check if we need to turn display on or off for night mode.

  displayTime = hourMinutes(false);
  isDisplayTimeNew = true;
  if (displayWidth >= 8) {
    // wide clock style config, different screen formats for 8+ tiles: HH:MM, HH:MM:SS, HH:MM *CF, HH:MM %RH, mm dd HH:MM,  HH:MM Www DD (12 chars! 8 tiles fit 10 chars! ,
    // 1=HH:MM, 2=HH:MM:SS, 3=HH:MM *CF, 4=HH:MM %RH, 5=mm dd HH:MM, 6=HH:MM mmdd, 7=HH:MM ddmm, 8=HH:MMWwwDD (or HH:MM Www DD on >= 10 tile display)
    String add;

    switch (wideClockStyle) {
    default:
        /* fall through */
    case WIDE_CLOCK_STYLE_HHMM:
        // No change this is normal clock display
        break;
    case WIDE_CLOCK_STYLE_HHMMSS:
        displayTime += secondsIndicator(false) + zeroPad(second());
        break;
    case WIDE_CLOCK_STYLE_HHMM_CF:
        // On Wide Display -- show the current temperature as well
        if (!weatherClient.getWeatherDataValid()) break;
        add = getTemperature(0);
        displayTime += " " + add + utf8ToCP437(getTemperatureUnit());
        break;
    case WIDE_CLOCK_STYLE_HHMM_RH:
        if (!weatherClient.getWeatherDataValid()) break;
        displayTime += " " + String(weatherClient.getHumidity()) + "%";
        break;
    case WIDE_CLOCK_STYLE_MMDD_HHMM:
        add = zeroPad(month())+zeroPad(day());
        displayTime = add + " " + displayTime;
        break;
    case WIDE_CLOCK_STYLE_HHMM_MMDD:
        add = zeroPad(month())+zeroPad(day());
        displayTime += " " + add;
        break;
    case WIDE_CLOCK_STYLE_HHMM_DDMM:
        add = zeroPad(day())+zeroPad(month());
        displayTime += " " + add;
        break;
    case WIDE_CLOCK_STYLE_HHMM_WWWDD:
        String add = getDayName(weekday());
        if (displayWidth >= 10) {
          add.remove(3);
          add = " " + add + " ";
        } else {
          add.remove(3);
        }
        add += spacePad(day());
        displayTime += add;
        break;
    }
  }
}


String hourMinutes(bool isRefresh) {
  if (is24hour) {
    return spacePad(hour()) + secondsIndicator(isRefresh) + zeroPad(minute());
  } else {
    return spacePad(hourFormat12()) + secondsIndicator(isRefresh) + zeroPad(minute());
  }
}

char secondsIndicator(bool isRefresh) {
  char rtnValue = ':';
  if (!isRefresh && !isQuietPeriodNoBlinkNoscroll && flashOnSeconds && ((second() % 2) == 0)) {
    rtnValue = ' ';
  }
  return rtnValue;
}

// The web interface is limited to the setup page until the user has set a password
bool isPasswordSet() {
  return (www_password[0] != 0) && (strcmp(www_password, WWW_PASSWORD_OLD_DEFAULT) != 0);
}

bool credentialsOk() {
  return isPasswordSet() && server.authenticate(www_username, www_password);
}

bool authentication() {
  if (isBasicAuth) {
    return credentialsOk();
  }
  return true; // Authentication not required
}

// Browsers also send the stored user/password with requests that come from other web sites (cross-site request
// forgery). Reject those, using the Origin or Referer header. Tools like curl send neither.
bool isSameOrigin() {
  String origin = server.header(F("Origin"));
  if (origin.length() == 0) origin = server.header(F("Referer"));
  if (origin.length() == 0) return true;
  int idx = origin.indexOf(F("://"));
  if (idx < 0) return false; // e.g. "null"
  origin.remove(0, idx + 3);
  idx = origin.indexOf('/');
  if (idx >= 0) origin.remove(idx);
  return origin.equalsIgnoreCase(server.hostHeader());
}

// Check if a page may be shown. When this returns false, the response was already sent
bool authorizePage() {
  if (!isPasswordSet()) {
    redirectTo(F("/setup"));
    return false;
  }
  if (!authentication()) {
    server.requestAuthentication();
    return false;
  }
  return true;
}

// Check if a request that changes something is allowed. When this returns false, the response was already sent
bool authorizeAction() {
  if (!isSameOrigin()) {
    server.send(403, F("text/plain"), F("Request from other web site rejected"));
    return false;
  }
  return authorizePage();
}

// Get a text argument from a web form, without the control characters (such as newline, that would break the config file)
String getTextArg(const __FlashStringHelper *name, unsigned int maxLen) {
  String in = server.arg(name);
  String out;
  out.reserve(in.length());
  for (unsigned int i = 0; i < in.length(); i++) {
    if (((uint8_t)in[i] >= ' ') && (in[i] != 0x7F)) out += in[i];
  }
  out.trim();
  if (out.length() > maxLen) out.remove(maxLen);
  return out;
}

// Get a number from a web form, or keep the current value when missing (e.g. disabled form fields are not sent)
int getIntArg(const __FlashStringHelper *name, int current) {
  return server.hasArg(name) ? server.arg(name).toInt() : current;
}

// Get a time "HH:MM" from a web form, returns seconds since midnight or -1 when not set
int getTimeArg(const __FlashStringHelper *name) {
  String s = server.arg(name);
  int colon = s.indexOf(':');
  if (colon <= 0) return -1;
  int t = TIME_HHMM(s.toInt(), s.substring(colon + 1).toInt());
  return ((t >= 0) && (t < TIME_HHMM(24,0))) ? t : -1;
}

// Set new user and password. An empty argument keeps the current value.
// Returns an error message, or an empty string when OK
String setCredentials(const String &user, const String &password) {
  if (user.indexOf(':') >= 0) {
    return F("The User ID can not contain a colon.");
  }
  if (password.length() > 0) {
    if ((password.length() < WWW_PASSWORD_MIN_LEN) || (password.length() >= sizeof(www_password))) {
      return F("The password must be 8 to 31 characters long.");
    }
    if (password == WWW_PASSWORD_OLD_DEFAULT) {
      return F("Please choose another password.");
    }
    password.toCharArray(www_password, sizeof(www_password));
  }
  if (user.length() > 0) {
    user.toCharArray(www_username, sizeof(www_username));
  }
  return "";
}

void webDisplayError(const String &message) {
  webDisplayMessage(String(F("<p><strong>")) + message + F("</strong></p><p><a href='javascript:history.back()'>Back</a></p>"));
}

void webDisplayRestart(const __FlashStringHelper *message) {
  webDisplayMessage(String(F("<p>")) + message + FPSTR(webRestartMessage));
}

void handleSetup() {
  if (isPasswordSet()) return redirectHome();
  String form = FPSTR(webSetupForm);
  form.replace(F("%CFGUID%"), EncodeHtmlSpecialChars(www_username));
  webDisplayMessage(form);
}

void handleSaveSetup() {
  if (isPasswordSet()) return redirectHome(); // use the configuration page to change the password
  if (!isSameOrigin()) {
    server.send(403, F("text/plain"), F("Request from other web site rejected"));
    return;
  }
  String password = getTextArg(F("password"), 64);
  if (password.length() == 0) return webDisplayError(F("Please enter a password."));
  if (password != getTextArg(F("password2"), 64)) return webDisplayError(F("The passwords are not the same."));
  String error = setCredentials(getTextArg(F("userid"), 20), password);
  if (error.length() > 0) return webDisplayError(error);
  isBasicAuth = true;
  writeConfiguration();
  // restart to enable OTA updates with this password
  webDisplayRestart(F("The password is saved."));
  scheduleAction(ACTION_RESTART);
}

void handlePull() {
  if (!authorizeAction()) return;
  isWeatherRefreshRequested = true; // this will force a data pull for new weather
  redirectHome();
}

#if COMPILE_MQTT
void handleSaveMqtt() {
  if (!authorizeAction()) return;
  // test that some important args are present to accept new config
  if (server.hasArg(F("mqttAddress")) &&
      server.hasArg(F("mqttPort")) &&
      server.hasArg(F("mqttTopic"))
    ) {

    isMqttEnabled = server.hasArg(F("displaymqtt"));
    MqttServer = getTextArg(F("mqttAddress"), MAX_SERVERNAME_LEN-1);
    MqttPort = getIntArg(F("mqttPort"), MqttPort);
    MqttTopic = getTextArg(F("mqttTopic"), 64);
    MqttAuthUser = getTextArg(F("mqttUser"), MAX_USRPW_LEN-1);
    String password = getTextArg(F("mqttPass"), MAX_USRPW_LEN-1);
    if (MqttAuthUser.length() == 0) {
      MqttAuthPass = "";
    } else if (password.length() > 0) {
      MqttAuthPass = password;
    }

    writeConfiguration();
  }
  redirectHome();
}
#endif

void handleSaveConfig() {
  bool configChangedMustRestart = false;
  if (!authorizeAction()) return;
  // test that some important args are present to accept new config
  if (server.hasArg(F("openWeatherMapApiKey")) &&
      server.hasArg(F("gloc")) &&
      server.hasArg(F("ntpServer")) &&
      server.hasArg(F("marqueeMsg")) &&
      server.hasArg(F("displaywidth")) &&
      server.hasArg(F("userid")) &&
      server.hasArg(F("stationpassword")) &&
      server.hasArg(F("theme")) &&
      server.hasArg(F("hostname")) &&
      server.hasArg(F("scrollspeed"))
      ) {

    // First the credentials, because these can be rejected
    String user = getTextArg(F("userid"), 20);
    String password = getTextArg(F("stationpassword"), 64);
    if (((user.length() > 0) && (user != www_username)) ||
        ((password.length() > 0) && (password != www_password))) {
      // always ask for the current password, also when the web interface is not protected
      if (!credentialsOk()) {
        return server.requestAuthentication();
      }
      String error = setCredentials(user, password);
      if (error.length() > 0) return webDisplayError(error);
      configChangedMustRestart = true; // the OTA password can only be set at startup
    }
    isBasicAuth = server.hasArg(F("isBasicAuth"));

    owmApiKey = getTextArg(F("openWeatherMapApiKey"), 40);
    isOwmHttps = server.hasArg(F("owmhttps"));
    geoLocation = getTextArg(F("gloc"), 40);
    timeZonePosix = getTextArg(F("timezone"), TIMEZONE_MAX_LEN-1);
    String oldNtpServer = ntpServer;
    ntpServer = getTextArg(F("ntpServer"), NTPSERVER_MAX_LEN-1);
    if (ntpServer != oldNtpServer) isClockSyncRequested = true;
    flashOnSeconds = server.hasArg(F("flashseconds")); // flashOnSeconds means blinking ':' on clock
    is24hour = server.hasArg(F("is24hour"));
    isPmIndicator = server.hasArg(F("isPM"));
    showTemperature = server.hasArg(F("showtemp"));
    showDate = server.hasArg(F("showdate"));
    showCity = server.hasArg(F("showcity"));
    showCondition = server.hasArg(F("showcondition"));
    showHumidity = server.hasArg(F("showhumidity"));
    showWind = server.hasArg(F("showwind"));
    showPressure = server.hasArg(F("showpressure"));
    showHighLow = server.hasArg(F("showhighlow"));
    isStaticDisplay = server.hasArg(F("statdisp"));
    isSysLed = server.hasArg(F("sysled"));
    language = getTextArg(F("lang"), 2);
    airPressureUnitCfg = getIntArg(F("presfmt"), airPressureUnitCfg);
    windSpeedUnitCfg = getIntArg(F("windfmt"), windSpeedUnitCfg);
    temperatureUnitCfg = getIntArg(F("tempfmt"), temperatureUnitCfg);
    marqueeMessage = getTextArg(F("marqueeMsg"), 320); // up to 80 characters, UTF-8 encoded
    quietTimeMode = getIntArg(F("qtmode"), quietTimeMode);
    quietTimeDimlevel = getIntArg(F("qtlvl"), quietTimeDimlevel);
    quietTimeStart = getTimeArg(F("qtstrt"));
    quietTimeEnd = getTimeArg(F("qtend"));
    displayIntensity = getIntArg(F("ledintensity"), displayIntensity);
    int n = getIntArg(F("displaywidth"), displayWidth);
    if ((displayWidth != n) && (n >= 4) && (n <= 32)) {
      displayWidth = n;
      configChangedMustRestart = true;
    }
    refreshDataInterval = getIntArg(F("refresh"), refreshDataInterval);
    themeColor = getTextArg(F("theme"), 20);
    displayScrollingInterval = getIntArg(F("refreshDisplay"), displayScrollingInterval);
    displayScrollSpeed = getIntArg(F("scrollspeed"), displayScrollSpeed);
    wideClockStyle = getIntArg(F("wideclockformat"), wideClockStyle);

    String oldHostname = hostname;
    hostname = getTextArg(F("hostname"), 24);
    validateConfiguration();
    if (hostname != oldHostname) {
      configChangedMustRestart = true;
    }
    matrix.fillScreen(CLEARSCREEN);
    writeConfiguration();
    Serial.println(F("handleSaveConfig: saved"));
    isWeatherRefreshRequested = true; // this will force a data pull for new weather
  }
  if (configChangedMustRestart) {
    webDisplayRestart(F("The configuration is saved."));
    scheduleAction(ACTION_RESTART);
  } else {
    redirectHome();
  }
}

void handleSystemReset() {
  if (!authorizeAction()) return;
  Serial.println(F("Reset System Configuration"));
  FS.remove(TZ_OFFSET_FILE);
  if (FS.exists(CONFIG) && !FS.remove(CONFIG)) {
    return webDisplayError(F("The settings could not be removed."));
  }
  webDisplayRestart(F("The settings are reset to default."));
  scheduleAction(ACTION_RESTART);
}

void handleRestart() {
  if (!authorizeAction()) return;
  webDisplayRestart(F(""));
  scheduleAction(ACTION_RESTART);
}

void handleForgetWifi() {
  if (!authorizeAction()) return;
  webDisplayMessage(F("<p>The WiFi connection is removed. Connect to the WiFi access point of the clock to configure a new one.</p>"));
  scheduleAction(ACTION_FORGET_WIFI);
}

// Execute the action a short time later, to allow the web page response to be sent
void scheduleAction(int action) {
  pendingAction = action;
  pendingActionTime = millis();
}

void processPendingAction() {
  if ((pendingAction == ACTION_NONE) || ((millis() - pendingActionTime) < 1000)) return;
  if (pendingAction == ACTION_FORGET_WIFI) {
    // WiFiManager
    // Local initialization. Once its business is done, there is no need to keep it around
    WiFiManager wifiManager;
    wifiManager.resetSettings();
  }
  pendingAction = ACTION_NONE;
  Serial.println(F("Restarting now..."));
  ESP.restart();
}

//***********************************************************************
// Firmware update page. This replaces ESP8266HTTPUpdateServer, because that accepts uploads from other web sites.
static bool isUpdateAllowed;
static bool isUpdateDone;
static String updateError;

void handleUpdatePage() {
  if (!isPasswordSet()) return redirectTo(F("/setup"));
  // always needs the password, also when the web interface is not protected
  if (!credentialsOk()) return server.requestAuthentication();
  webDisplayMessage(FPSTR(webUpdateForm));
}

static void setUpdateError() {
  updateError = Update.getErrorString();
  Serial.println(F("Update error: ") + updateError);
}

// Receives the file, in parts
void handleUpdateUpload() {
  HTTPUpload& upload = server.upload();

  if (upload.status == UPLOAD_FILE_START) {
    updateError.clear();
    isUpdateDone = false;
    isUpdateAllowed = isSameOrigin() && credentialsOk();
    if (!isUpdateAllowed) return;
    Serial.println(F("Update: ") + upload.filename);
    bool isStarted;
    if (upload.name == F("filesystem")) {
      close_all_fs();
      isStarted = Update.begin((size_t)FS_end - (size_t)FS_start, U_FS);
    } else {
      isStarted = Update.begin((ESP.getFreeSketchSpace() - 0x1000) & 0xFFFFF000, U_FLASH);
    }
    if (!isStarted) setUpdateError();
  } else if (!isUpdateAllowed) {
    return;
  } else if (upload.status == UPLOAD_FILE_WRITE) {
    if ((updateError.length() == 0) && (Update.write(upload.buf, upload.currentSize) != upload.currentSize)) {
      setUpdateError();
    }
  } else if (upload.status == UPLOAD_FILE_END) {
    if (updateError.length() == 0) {
      if (Update.end(true)) { // true: set the size to the current progress
        isUpdateDone = true;
      } else {
        setUpdateError();
      }
    }
  } else if (upload.status == UPLOAD_FILE_ABORTED) {
    Update.end();
    isUpdateAllowed = false;
    Serial.println(F("Update was aborted"));
  }
  esp_yield();
}

// Called when the upload is complete
void handleUpdateDone() {
  bool isAllowed = isUpdateAllowed;
  isUpdateAllowed = false;
  if (!isSameOrigin()) {
    server.send(403, F("text/plain"), F("Request from other web site rejected"));
  } else if (!isAllowed) {
    server.requestAuthentication();
  } else if (!isUpdateDone) {
    webDisplayError(String(F("Update error: ")) + EncodeHtmlSpecialChars(updateError));
  } else {
    webDisplayRestart(F("Update success."));
    scheduleAction(ACTION_RESTART);
  }
}

#if COMPILE_MQTT
void handleMqttConfigure() {
  if (!authorizePage()) return;
  onBoardLed(LED_ON);

  sendHeader();

  String form = FPSTR(webMQTTform);
  form.replace(F("%MQTT_CB%"), (isMqttEnabled) ? "checked" : "");
  form.replace(F("%MQTT_ADR%"), EncodeHtmlSpecialChars(MqttServer));
  form.replace(F("%MQTT_PRT%"), String(MqttPort));
  form.replace(F("%MQTT_TOP%"), EncodeHtmlSpecialChars(MqttTopic));
  form.replace(F("%MQTT_USR%"), EncodeHtmlSpecialChars(MqttAuthUser));

  server.sendContent(form);
  form.clear();

  sendFooter();

  server.sendContent("");
  server.client().stop();
  onBoardLed(LED_OFF);
}
#endif

void handleConfigure() {
  if (!authorizePage()) return;
  onBoardLed(LED_ON);

  sendHeader();

  String form = FPSTR(webChangeForm1);
  form.reserve(form.length() + 600); // this form gets larger with all replaces
  form.replace(F("%OWMKEY%"), EncodeHtmlSpecialChars(owmApiKey));
  form.replace(F("%NTPSVR%"), EncodeHtmlSpecialChars(ntpServer));
  form.replace(F("%CTYNM%"), (weatherClient.getCity() != "") ?
      EncodeHtmlSpecialChars(weatherClient.getCity() + ", " + weatherClient.getCountry()) + " @ " + String(weatherClient.getLat(),6) + "," + String(weatherClient.getLon(),6)  : "");
  form.replace(F("%GLOC%"), EncodeHtmlSpecialChars(geoLocation));
  form.replace(F("%MSG%"), EncodeHtmlSpecialChars(marqueeMessage));
  form.replace(F("%TZ%"), EncodeHtmlSpecialChars(timeZonePosix));
  form.replace(F("%HTTPS_CB%"), (isOwmHttps) ? "checked" : "");
  form.replace(F("%TEMP_CB%"), (showTemperature) ? "checked" : "");
  form.replace(F("%DATE_CB%"), (showDate) ? "checked" : "");
  form.replace(F("%CITY_CB%"), (showCity) ? "checked" : "");
  form.replace(F("%COND_CB%"), (showCondition) ? "checked" : "");
  form.replace(F("%HUM_CB%"), (showHumidity) ? "checked" : "");
  form.replace(F("%WIND_CB%"), (showWind) ? "checked" : "");
  form.replace(F("%PRES_CB%"), (showPressure) ? "checked" : "");
  form.replace(F("%HILO_CB%"), (showHighLow) ? "checked" : "");
  server.sendContent(form);

  form = FPSTR(webChangeForm2);
  form.reserve(4000); // this form gets quite big with all replaces
  // create language select list
  String langOptions;
  langOptions.reserve(400);
  for (int l=0; l<NUM_LANGUAGES; l++) {
    langOptions += F("<option value='");
    langOptions += getLanguageCode(static_cast<lang_t>(l));
    if (l == (int)language_id) {
      langOptions += F("' selected>");
    } else {
      langOptions += F("'>");
    }
    langOptions += getLanguageName(static_cast<lang_t>(l));
    langOptions += F("</option>");
  }
  form.replace(F("%LANG_OPT%"), langOptions);

  String temperatureFormatOptions;
  for (int i=0; i<TU_MAX; i++) {
    temperatureFormatOptions += F("<option value='");
    temperatureFormatOptions += String(i);
    if (i == temperatureUnitCfg) {
      temperatureFormatOptions += F("' selected>");
    } else {
      temperatureFormatOptions += F("'>");
    }
    temperatureFormatOptions += getTemperatureName(static_cast<temperatureUnits_t>(i));
    temperatureFormatOptions += F("</option>");
  }
  form.replace(F("%TF_OPT%"), temperatureFormatOptions);

  String windspeedFormatOptions;
  for (int i=0; i<WSU_MAX; i++) {
    windspeedFormatOptions += F("<option value='");;
    windspeedFormatOptions += String(i);
    if (i == windSpeedUnitCfg) {
      windspeedFormatOptions += F("' selected>");
    } else {
      windspeedFormatOptions += F("'>");
    }
    windspeedFormatOptions += getWindSpeedName(static_cast<windSpeedUnits_t>(i));
    windspeedFormatOptions += F("</option>");
  }
  form.replace(F("%WF_OPT%"), windspeedFormatOptions);

  String airPressuleFormatOptions;
  for (int i=0; i<APU_MAX; i++) {
    airPressuleFormatOptions += F("<option value='");;
    airPressuleFormatOptions += String(i);
    if (i == airPressureUnitCfg) {
      airPressuleFormatOptions += F("' selected>");
    } else {
      airPressuleFormatOptions += F("'>");
    }
    airPressuleFormatOptions += getAirPressureName(static_cast<airPressureUnits_t>(i));
    airPressuleFormatOptions += F("</option>");
  }
  form.replace(F("%PF_OPT%"), airPressuleFormatOptions);

  form.replace(F("%24HR_CB%"), (is24hour) ? "checked" : "");
  form.replace(F("%PM_CB%"), (isPmIndicator) ? "checked" : "");
  form.replace(F("%FLASH_CB%"), (flashOnSeconds) ? "checked" : "");
  form.replace(F("%STATDISP_CB%"), (isStaticDisplay) ? "checked" : "");
  String qtmode = String(quietTimeMode);
  String qtmOptions = F("<option value='0'>Disabled</option><option value='1'>Display Off</option><option value='2'>Dimmed</option><option value='3'>Dimmed and No Motion</option>");
  qtmOptions.replace(qtmode + "'", qtmode + "' selected");
  form.replace(F("%QTM_OPT%"), String(qtmOptions));
  form.replace(F("%QTDIM%"), String(quietTimeDimlevel));
  form.replace(F("%QTST%"), (quietTimeStart<0)? "--:--" : String(zeroPad(quietTimeStart/3600)+':'+zeroPad((quietTimeStart/60)%60)));
  form.replace(F("%QTEND%"), (quietTimeEnd<0)? "--:--" : String(zeroPad(quietTimeEnd/3600)+':'+zeroPad((quietTimeEnd/60)%60)));
  form.replace(F("%INTY_OPT%"), String(displayIntensity));
  form.replace(F("%DTW_OPT%"), String(displayWidth));
  String dSpeed = String(displayScrollSpeed);
  String scrollOptions = F("<option value='35'>Slow</option><option value='25'>Normal</option><option value='15'>Fast</option><option value='10'>Very Fast</option>");
  scrollOptions.replace(dSpeed + "'", dSpeed + "' selected");
  form.replace(F("%SCRL_OPT%"), scrollOptions);
  String minutes = String(refreshDataInterval);
  String options = F("<option>5</option><option>10</option><option>15</option><option>20</option><option>30</option><option>60</option>");
  options.replace(">" + minutes + "<", " selected>" + minutes + "<");
  form.replace(F("%RFSH_OPT%"), options);
  form.replace(F("%RFSH_DISP%"), String(displayScrollingInterval));
  form.replace(F("%SYSLED_CB%"), (isSysLed) ? "checked" : "");
  // Wide display options: 1=HH:MM, 2=HH:MM:SS, 3=HH:MM *CF, 4=HH:MM %RH, 5=mm dd HH:MM, 6=HH:MM mmdd, 7=HH:MM ddmm, 8=HH:MM WwwDD,
  String clockOptions = F("<option value=1>HH:MM</option><option value=2>HH:MM:SS</option><option value=3>HH:MM *CF</option><option value=4>HH:MM %RH</option><option value=5>mmdd HH:MM</option><option value=6>HH:MM mmdd</option><option value=7>HH:MM ddmm</option><option value=8>HH:MMWwwDD</option>");
  clockOptions.replace(String(wideClockStyle) + '>', String(wideClockStyle) + F(" selected>"));
  form.replace(F("%WCLK_OPT%"), clockOptions);
  if (displayWidth < 8) {
    form.replace(F("$WCLKDIS$"),F("disabled"));
  } else {
    form.replace(F("$WCLKDIS$"),"");
  }

  server.sendContent(form); //Send another chunk of the form

  form = FPSTR(webChangeForm3);
  String themeOptions = FPSTR(webColorThemes);
  themeOptions.reserve(550);
  themeOptions.replace(">" + String(themeColor) + "<", " selected>" + String(themeColor) + "<");
  form.replace(F("%THEME_OPT%"), themeOptions);
  form.replace(F("%AUTH_CB%"), (isBasicAuth) ? "checked" : "");
  form.replace(F("%CFGUID%"), EncodeHtmlSpecialChars(www_username));
  form.replace(F("%CFGHN%"), EncodeHtmlSpecialChars(hostname));
  server.sendContent(form); // Send the second chunk of Data

  sendFooter();

  server.sendContent("");
  server.client().stop();
  onBoardLed(LED_OFF);
}

void handleDisplayToggle() {
  if (!authorizeAction()) return;
  displayOn = !displayOn;
  enableDisplay(displayOn);
  Serial.println(F("Display turned ") + String((displayOn) ? "ON" : "OFF"));

  redirectHome();
}

//***********************************************************************
/*  getWeatherData() is the main function to get weather data from the
 *  configured weather provider, currently OpenWeatherMap, but in the
 *  future maybe also others like Weatherbit or MeteoBlue.
 *  It is called every x minutes as set by refreshDataInterval, but can
 *  also be called manually from the web interface to force a data refresh,
 *  and is also called at startup to get initial weather data and the time zone.
 */
void getWeatherData()
{

  if (displayOn) {
    onBoardLed(LED_ON);
    matrix.fillScreen(CLEARSCREEN);
    Serial.println();

    if (firstTimeSync != 0) {
      centerPrint(displayTime, true);
    } else {
      centerPrint("...");
    }
    matrix.drawPixel(0, 7, HIGH);
    matrix.drawPixel(0, 6, HIGH);
    matrix.drawPixel(0, 5, HIGH);
    matrix.write();
  }

  isWeatherRefreshRequested = false;
  bool isUpdated = weatherClient.updateWeather();
  weatherLastAttempt = millis();
  if (weatherClient.getErrorMessage() != "") {
    displayScrollErrorMessage(weatherClient.getErrorMessage(), true);
    lastMqttStatusPubTimestamp = 0; // publish mqtt status after weather data recovery
  }
  if (isUpdated) {
    Serial.println(F("Weather data updated"));
    weatherFailCount = 0;

    // Set current timezone (adapts to DST when region supports that), unless it is configured manually
    if (!hasManualTimeZone()) {
      set_timeZoneSec(weatherClient.getTimeZoneSeconds());
      saveTimeZoneOffset(weatherClient.getTimeZoneSeconds());
    }

    if ((firstTimeSync == 0) || (ntpFailCount >= 3)) {
      // when NTP fails, we use the header time from the weather report as the current time,
      // even though that is not very accurate, at least it is better than nothing and allows
      // the clock to show something other than 00:00 until the next successful NTP sync.
      uint32_t t = weatherClient.getHdrDate();
      if ((t > TIME_VALID_MIN) && (t < TIME_VALID_MAX)) {
        Serial.println(F("Using weather header time as fallback"));
        setTime(t + get_timeZoneSec());
        updateManualTimeZone();
        if (firstTimeSync == 0) firstTimeSync = now();
      }
    }
    lastRefreshDataTimestamp = now();
  } else if (weatherFailCount < 255) {
    weatherFailCount++;
  }

  if (displayOn) {
    Serial.println(F("Version: " VERSION));
    Serial.println();
    onBoardLed(LED_OFF);
  }
}

// Check if it is time to get new weather data
bool isWeatherDataDue() {
  if (weatherFailCount == 0) {
    return (lastRefreshDataTimestamp == 0) || (getMinutesFromLastRefresh() >= refreshDataInterval);
  }
  // after a failure, retry after 1, 2, 4, 8... minutes, up to the normal interval
  int delayMinutes = (weatherFailCount > 6) ? 60 : (1 << (weatherFailCount - 1));
  if (delayMinutes > refreshDataInterval) delayMinutes = refreshDataInterval;
  // this is checked once a minute: subtract some seconds to not miss it by a small margin
  return (millis() - weatherLastAttempt) >= (delayMinutes * 60000UL - 10000UL);
}

// Check if it is time to synchronize the clock with the NTP server
bool isClockSyncDue() {
  int delayMinutes = ntpSyncInterval;
  if (firstTimeSync == 0) {
    delayMinutes = 1; // time is not known yet
  } else if (ntpFailCount > 0) {
    delayMinutes = 5;
  }
  return (millis() - ntpLastAttempt) >= (delayMinutes * 60000UL - 10000UL);
}

// Synchronize the clock with the NTP server. This is independent of the weather data.
bool syncClock() {
  Serial.println(F("Updating Time..."));
  isClockSyncRequested = false;
  uint32_t t = getNtpTime();
  ntpLastAttempt = millis();
  if (t == 0) {
    if (ntpFailCount < 255) ntpFailCount++;
    Serial.printf_P(PSTR("NTP failed, try %d\n"), ntpFailCount);
    return false;
  }
  Serial.printf_P(PSTR("setTime %u = %s, delta %d\n"), t, getDateTimeString(t), (int)(t - (uint32_t)now()));
  ntpFailCount = 0; // reset failure count on successful sync
  setTime(t);
  if (firstTimeSync == 0) firstTimeSync = t;
  return true;
}

// Remember the time zone of the weather location, for when there is no weather data after a restart
static int savedTimeZoneOffset = 0;

void saveTimeZoneOffset(int offset) {
  if (offset == savedTimeZoneOffset) return; // no need to write the flash memory
  File f = FS.open(TZ_OFFSET_FILE, "w");
  if (f) {
    f.println(offset);
    savedTimeZoneOffset = offset;
    f.close();
  }
}

void loadTimeZoneOffset() {
  if (!FS.exists(TZ_OFFSET_FILE)) return;
  File f = FS.open(TZ_OFFSET_FILE, "r");
  if (f) {
    int offset = f.readStringUntil('\n').toInt();
    f.close();
    // time zones range from UTC-12 to UTC+14
    if ((offset >= -12*3600) && (offset <= 14*3600)) {
      savedTimeZoneOffset = offset;
      set_timeZoneSec(offset);
    }
  }
}

bool publishMqttStatus() {
  bool retval = false;
  #if COMPILE_MQTT
  if (isMqttEnabled && mqttClient.connected()) {
    // after first connection (and every 60 minutes), when time and weather are also connected, publish one time
    // the current values of hostname and IP address
    // this is useful for home automation systems to identify the device
    // Post to unique status topic, containing hostname with value IP address
    String datestr = String(year()) + zeroPad(month()) + zeroPad(day());
    String timestr = zeroPad(hour()) + zeroPad(minute()) + zeroPad(second());
    String pubtopic(MqttTopic);
    if (pubtopic.lastIndexOf('/') > 0)
      pubtopic = pubtopic.substring(0, pubtopic.lastIndexOf('/'));
    pubtopic += "/";
    pubtopic += WiFi.getHostname();
    pubtopic += "/status";
    // {"device":"CLOCK-123456","ip":"...","date":"20250101","time":"123456","temp":"23.5 °C","hum":"56 %","wind":"15 kmh","cond":"Clear sky"}
    JsonDocument jdoc;
    jdoc["device"] = WiFi.getHostname();
    jdoc["ip"] = WiFi.localIP().toString();
    jdoc["date"] = datestr;
    jdoc["time"] = timestr;
    jdoc["temp"] = getTemperature() + ' ' + getTemperatureUnit();
    jdoc["hum"] = String(weatherClient.getHumidity()) + F(" %");
    jdoc["wind"] = getWindSpeed() + ' ' + getWindSpeedUnit();
    jdoc["cond"] = weatherClient.getWeatherDescription();
    String msg;
    serializeJson(jdoc, msg);

    if (mqttClient.publish(pubtopic.c_str(), msg.c_str())) {
      Serial.printf_P(PSTR("MQTT publish to %s: %s\n"), pubtopic.c_str(), msg.c_str());
      retval = true;
    } else {
      Serial.printf_P(PSTR("MQTT publish to %s FAILED\n"), pubtopic.c_str());
      retval = false;
    }
  }
  #endif
  return retval;
}

void webDisplayMessage(const String &message) {
  onBoardLed(LED_ON);

  sendHeader();
  server.sendContent(message);
  sendFooter();
  server.sendContent("");
  server.client().stop();

  onBoardLed(LED_OFF);
}

void redirectHome() {
  // Send them back to the Root Directory
  redirectTo(F("/"));
}

void redirectTo(const __FlashStringHelper *location) {
  server.sendHeader(F("Location"), location, true);
  server.sendHeader(F("Cache-Control"), F("no-cache, no-store"));
  server.sendHeader(F("Pragma"), F("no-cache"));
  server.sendHeader(F("Expires"), "-1");
  server.send(303, F("text/plain"), ""); // 303 See Other: always continue with GET
  server.client().stop();
}

void sendHeader(bool isMainPage) {
  server.sendHeader(F("Cache-Control"), F("no-cache, no-store"));
  server.sendHeader(F("Pragma"), F("no-cache"));
  server.sendHeader(F("Expires"), "-1");
  server.setContentLength(CONTENT_LENGTH_UNKNOWN);
  server.send(200, F("text/html"), "");

  String html = FPSTR(webHeaderHtml);
  html.replace(F("$COLOR$"), themeColor);
  server.sendContent(html);
  if (isMainPage) {
    server.sendContent(FPSTR(webHeaderMainPage));
  }
  html = FPSTR(webBody1);
  html.replace(F("$ICO$"), EncodeHtmlSpecialChars(weatherClient.getIcon()));
  html.replace(F("$IDES$"), EncodeHtmlSpecialChars(weatherClient.getWeatherDescription()));
  server.sendContent(html);

  server.sendContent(FPSTR(webActions1));
  server.sendContent(FPSTR((displayOn)? webActions2_ON:webActions2_OFF));
  server.sendContent(FPSTR(webActions3));

  server.sendContent(FPSTR(webBody2));
  if (isMainPage) {
    server.sendContent(FPSTR(webBody2MainPage));
  }
}

void sendFooter() {
  int8_t rssi = getWifiQuality();
  Serial.printf_P(PSTR("Signal Strength (RSSI): %d%%, %d db\n"), rssi, WiFi.RSSI());
  String html = FPSTR(webFooterHtml);

  html.replace(F("$UPD$"), getTimeTillUpdate());
  html.replace(F("$RSSI$"), String(rssi));
  server.sendContent(html);
}

void webDisplayWeatherData() {
  if (!isPasswordSet()) return redirectTo(F("/setup"));
  onBoardLed(LED_ON);
  String html;

  sendHeader(true);

  // Display current date and time in preferred format
  String dtstr = getLocaleLongDateStr(now(), language_id, true, true, isUsImperial) + ", ";

  if (is24hour) {
    dtstr += zeroPad(hour()) + ":" + zeroPad(minute());
  } else {
    dtstr += String(hourFormat12()) + ":" + zeroPad(minute()) + ", " + getAmPm(isPM());
  }

  Serial.print(F("Main page update "));
  Serial.println(dtstr);
  Serial.println(getTemperature(1) + getTemperatureUnit());
  //Serial.println(weatherClient.getCity());
  //Serial.println(weatherClient.getWeatherCondition());
  //Serial.println(weatherClient.getWeatherDescription());
  Serial.print(F("UpdateTime: "));
  Serial.println(get24HrColonMin(weatherClient.getReportTimestamp() + get_timeZoneSec()));
  //Serial.print(F("SunRiseTime: "));
  //Serial.println(get24HrColonMin(weatherClient.getSunRise() + get_timeZoneSec()));
  //Serial.print(F("SunSetTime: "));
  //Serial.println(get24HrColonMin(weatherClient.getSunSet() + get_timeZoneSec()));

  if (firstTimeSync == 0) {
    html += F("<p>waiting for first time sync...</p>");
  }
  if (weatherClient.getCity().length() == 0) {
    html += F("<p>Waiting for first weather report... , or</p>"
      "<p>Please <a href='/configure'>Configure Weather</a> API</p>");
    if (weatherClient.getErrorMessage() != "") {
      html += F("<p>Weather Error: <strong>") + EncodeHtmlSpecialChars(weatherClient.getErrorMessage()) + F("</strong></p>");
    }
  } else {
    html.reserve(512);
    html += F("<div class='w3-cell-row' style='width:100%'><h2>");
    html += EncodeHtmlSpecialChars(weatherClient.getCity() + ", " + weatherClient.getCountry());
    html += F("</h2></div><div class='w3-cell-row'>"
      "<div class='w3-cell w3-left w3-medium' style='width:120px'>"
      "<img src='http://openweathermap.org/img/wn/");
    html += EncodeHtmlSpecialChars(weatherClient.getIcon());
    html += F("@2x.png' alt='");
    html += EncodeHtmlSpecialChars(weatherClient.getWeatherDescription());
    html += F("'><br>");
    html += weatherClient.getHumidity();
    html += F("% <span class='w3-tiny'>RH</span><br>");
    html += getAirPressure();
    html += F(" <span class='w3-tiny'>");
    html += getAirPressureUnit();
    html += F("</span><br>"
      "Wind ");
    html += getWindDirectionString(weatherClient.getWindDirection());
    html += F(" /<br>&nbsp;&nbsp;");
    html += getWindSpeed(1);
    html += F("&nbsp;<span class='w3-tiny'>");
    html += getWindSpeedUnit();
    html += F("</span><br>"
      "</div>"
      "<div class='w3-cell w3-container' style='width:100%'><p>");
    server.sendContent(html);
    String clouds;
    if ((weatherClient.getCloudCoverage() > 0) && (weatherClient.getWeatherDescription().indexOf("louds")>0)) {
       clouds = String(weatherClient.getCloudCoverage()) + " %";
    }
    html.clear();
    html.reserve(1024);
    html += EncodeHtmlSpecialChars(weatherClient.getWeatherCondition() + " (" + weatherClient.getWeatherDescription() + ") ");
    html += clouds + "<br>";
    html += getTemperature(1) + ' ' + getTemperatureUnit() + "<br>";
    html += getTemperatureHigh(1) + "/" + getTemperatureLow(1) + " " + getTemperatureUnit() + "<br>"
      "SunRise " + get24HrColonMin(weatherClient.getSunRise() + get_timeZoneSec()) + "<br>"
      "SunSet " + get24HrColonMin(weatherClient.getSunSet() + get_timeZoneSec()) + "<br>"
      "Updated " + get24HrColonMin(weatherClient.getReportTimestamp() + get_timeZoneSec()) +
      F("<br>"
        "<a href='https://www.google.com/maps/@") + weatherClient.getLat() + "," + weatherClient.getLon() + F(",10000m/data=!3m1!1e3' target='_BLANK'><i class='fas fa-map-marker' style='color:red'></i> Map It!</a><br>"
      "</p></div></div>"
      "<div class='w3-cell-row' style='width:100%'><h3>") + dtstr  + F("</h3></div>"
      "<p>LED Display Language is set to ") + String(getLanguageName(getCurrentLanguageId())) + F(" (") + String(getLanguageCode(getCurrentLanguageId())) +
      F(")<br>");

    html += F("</p><hr>");
  }


  server.sendContent(html); // spit out what we got
  html.clear(); // fresh start

  #if COMPILE_MQTT
  if (isMqttEnabled) {
    if (mqttClient.getError().length() == 0) {
      html = F("<div class='w3-cell-row'><b>MQTT</b><br>"
             "Last Message: <b>") + EncodeHtmlSpecialChars(mqttClient.getLastMqttMessage()) + F("</b><br>"
             "</div><br><hr>");
    } else {
      html = F("<div class='w3-cell-row'><b>MQTT Error</b><br>"
             "Please <a href='/configuremqtt' title='Configure'>Configure</a> for MQTT <a href='/configuremqtt' title='Configure'><i class='fas fa-cog'></i></a><br>"
             "Status: Error Connecting<br>"
             "Reason: ") + EncodeHtmlSpecialChars(mqttClient.getError()) + F("<br></div><br><hr>");
    }
    server.sendContent(html);
    html.clear();
  }
  #endif

  sendFooter();
  server.sendContent("");
  server.client().stop();
  onBoardLed(LED_OFF);
}

void configModeCallback(WiFiManager* myWiFiManager) {
  Serial.println(F("Entered config mode"));
  Serial.println(WiFi.softAPIP());
  Serial.println(F("Wifi Manager"));
  Serial.println(F("Please connect to AP"));
  Serial.println(myWiFiManager->getConfigPortalSSID());
  Serial.println(F("To setup Wifi Configuration"));
  scrollMessageWait(F("Please Connect to AP: ") + String(myWiFiManager->getConfigPortalSSID()));
  centerPrint("wifi");
}

void onBoardLed(bool on) {
  if (isSysLed) {
    digitalWrite(LED_ONBOARD, on);
  }
}

void flashLED(int number, int delayTime) {
  for (int inx = 0; inx < number; inx++) {
#ifdef BUZZER_PIN
    tone(BUZZER_PIN, 440, delayTime);
#endif
    delay(delayTime);
    onBoardLed(LED_ON);
    delay(delayTime);
    onBoardLed(LED_OFF);
    delay(delayTime);
  }
#ifdef BUZZER_PIN
  noTone(BUZZER_PIN);
#endif
}



String getWindDirectionString(int windDirectionDegrees) {
  // get wind direction names from translation resource
  String dirstr = getTranslation(TR_WINDDIRECTIONS);

  // convert degrees 0..360 into 16 segments
  // 16 segments: N, NNE, NE, ENE, E, ESE, SE, SSE, S, SSW, SW, WSW, W, WNW, NW, NNW ;
  int val = ((windDirectionDegrees*16 + 180) / 360) % 16;

  String retv = findWordInCommaList(dirstr, val, 16);
  //Serial.printf_P(PSTR("WindDir: %d deg = seg %d = %s\n"), windDirectionDegrees,val, retv.c_str());
  return retv;
}

/* Air pressure units */
const char airPressureStr[] PROGMEM = "mb,hPa,mmHg,inHg,psi,atm";
const char airPressureNameStr[] PROGMEM = "millibar,hectopascal,mm of mercury,inches of mercury,pounds/sq inch (psi),Atmosphere";
String getAirPressureUnit(airPressureUnits_t apu) {
  String dirstr = FPSTR(airPressureStr);
  return findWordInCommaList(dirstr, (int)apu, APU_MAX);
}
String getAirPressureName(airPressureUnits_t apu) {
  String dirstr = FPSTR(airPressureNameStr);
  return findWordInCommaList(dirstr, (int)apu, APU_MAX);
}
String getAirPressureUnit() {
  return getAirPressureUnit(static_cast<airPressureUnits_t>(airPressureUnitCfg));
}
String getAirPressure() {
  String rv;
  int decimals = 0;
  if (airPressureUnitCfg == APU_INHG) {
    decimals = 1; // inches of mercury with 1 decimals (value is around 30 for sea level)
  } else if (airPressureUnitCfg == APU_PSI) {
    decimals = 1; // psi with 1 decimals (value is around 14 for sea level)
  } else if (airPressureUnitCfg == APU_ATM) {
    decimals = 3; // Atmosphere with 3 decimals (value is around 1 for sea level)
  }
  rv = String(weatherClient.getPressure(static_cast<airPressureUnits_t>(airPressureUnitCfg)), decimals);
  rv.trim();
  return rv;
}

// Wind speed units
const char windSpeedUnitStr[] PROGMEM = "m/s,kmh,mph,kn,Bft";
const char windSpeedNameStr[] PROGMEM = "m/s,km/h,mph,knots,Beaufort";
String getWindSpeedUnit(windSpeedUnits_t wsu) {
  String dirstr = FPSTR(windSpeedUnitStr);
  return findWordInCommaList(dirstr, (int)wsu, WSU_MAX);
}
String getWindSpeedName(windSpeedUnits_t wsu) {
  String dirstr = FPSTR(windSpeedNameStr);
  return findWordInCommaList(dirstr, (int)wsu, WSU_MAX);
}
String getWindSpeedUnit() {
  return getWindSpeedUnit(static_cast<windSpeedUnits_t>(windSpeedUnitCfg));
}
String getWindSpeed(int decimals) {
  String rv = String(weatherClient.getWindSpeed(static_cast<windSpeedUnits_t>(windSpeedUnitCfg)), decimals);
  rv.trim();
  return rv;
}

// temperature units
const char temperatureUnitsStr[] PROGMEM = "°C,°F,K";
const char temperatureNameStr[] PROGMEM = "Celsius,Fahrenheit,Kelvin";
String getTemperatureUnit(temperatureUnits_t tu) {
  String dirstr = FPSTR(temperatureUnitsStr);
  return findWordInCommaList(dirstr, (int)tu, TU_MAX);
}
String getTemperatureName(temperatureUnits_t tu) {
  String dirstr = FPSTR(temperatureNameStr);
  return findWordInCommaList(dirstr, (int)tu, TU_MAX);
}
String getTemperatureUnit() {
  return getTemperatureUnit(static_cast<temperatureUnits_t>(temperatureUnitCfg));
}
String getTemperature(int decimals) {
  String rv = String(weatherClient.getTemperature(static_cast<temperatureUnits_t>(temperatureUnitCfg)), decimals);
  rv.trim();
  return rv;
}
String getTemperatureLow(int decimals) {
  String rv = String(weatherClient.getTemperatureLow(static_cast<temperatureUnits_t>(temperatureUnitCfg)), decimals);
  rv.trim();
  return rv;
}
String getTemperatureHigh(int decimals) {
  String rv = String(weatherClient.getTemperatureHigh(static_cast<temperatureUnits_t>(temperatureUnitCfg)), decimals);
  rv.trim();
  return rv;
}


// converts the dBm to a range between 0 and 100%
int8_t getWifiQuality() {
  int32_t dbm = WiFi.RSSI();
  // found out that RSSI returns 31 when wifi connection is lost
  // we return -1 in that case
  if (dbm > 0)
  {
    return -1; // wifi error
  }
  else if (dbm <= -100) {
    return 0;
  } else if (dbm >= -50) {
    return 100;
  } else {
    return 2 * (dbm + 100);
  }
}

String getTimeTillUpdate() {
  char hms[10];
  long timeToUpdate = (((refreshDataInterval * 60) + lastRefreshDataTimestamp) - now());
  bool timeValid = now() > TIME_VALID_MIN;
  if (!timeValid || timeToUpdate < 0) {
    return F("N/A");
  }
  int hours = numberOfHours(timeToUpdate);
  int minutes = numberOfMinutes(timeToUpdate);
  int seconds = numberOfSeconds(timeToUpdate);
  sprintf_P(hms, PSTR("%d:%02d:%02d"), hours, minutes, seconds);

  return String(hms);
}

int getMinutesFromLastRefresh() {
  int minutes = (now() - lastRefreshDataTimestamp) / 60;
  if (minutes < 0) { // system time must have changed
    minutes = 0;
    if (lastRefreshDataTimestamp) lastRefreshDataTimestamp = now();
  }
  return minutes;
}

int getMinutesFromLastDisplayScroll() {
  int minutes = (now() - lastDisplayScrollTimestamp) / 60;
  if (minutes < 0) { // system time must have changed
    minutes = 0;
    lastDisplayScrollTimestamp = now();
  }
  return minutes;
}

// Convert a timestamp into a date time string in the format "YYYY-MM-DD HH:MM:SS"
// This is used for debugging and logging purposes, to show human readable date time instead of just a timestamp
const char * getDateTimeString(uint32_t timestamp) {
  static char buf[24];
  tmElements_t tm;
  breakTime(timestamp, tm);
  sprintf_P(buf, PSTR("%d-%02d-%02d %02d:%02d:%02d"), tmYearToCalendar(tm.Year), tm.Month, tm.Day, tm.Hour, tm.Minute, tm.Second);
  return buf;
}

// Turn the display on or off
void enableDisplay(bool enable) {
  displayOn = enable;
  if (enable) {
    matrix.shutdown(false);
    matrix.fillScreen(CLEARSCREEN);
    Serial.println(F("Display was turned ON: ") + get24HrColonMin(now()));
  } else {
    matrix.shutdown(true);
    Serial.println(F("Display was turned OFF: ") + get24HrColonMin(now()));
  }
}

// Check if we need to turn display on or off for night mode.
void checkDisplay()
{
  static int lastQuietTimeMode;
  if ((quietTimeMode == QTM_DISABLED) || (quietTimeMode != lastQuietTimeMode) || (quietTimeStart < 0) || (quietTimeEnd < 0)) {
    // When changing quiet mode while we are in the quiet period, the display may be unresponsive. Here we reset states.
    if (isQuietPeriod) {
      //Serial.println(F("Quiet time mode changed, resetting quiet time state"));
      isQuietPeriodNoBlinkNoscroll = false;
      isQuietPeriod = false;
      matrix.setIntensity(displayIntensity);
      enableDisplay(true);
    }
    if (quietTimeMode == lastQuietTimeMode) {
      return; // nothing else to do
    }
  }
  lastQuietTimeMode = quietTimeMode;
  int currentTime = TIME_HHMM(hour(), minute());
  if (((quietTimeStart > quietTimeEnd) && ((currentTime >= quietTimeStart) || (currentTime < quietTimeEnd))) ||
      ((quietTimeEnd > quietTimeStart) && ((currentTime >= quietTimeStart) && (currentTime < quietTimeEnd))) )
  {
    // We are in the quiet period
    isQuietPeriodNoBlinkNoscroll = (quietTimeMode == QTM_DIMMED_NOSCROLL);
    if ((quietTimeMode == QTM_DISPLAYOFF)) {
      if (isQuietPeriod == false) {
        //Serial.println(F("Entering quiet time period: Display OFF"));
        enableDisplay(false);
      }
    } else {
      matrix.setIntensity(quietTimeDimlevel);
    }
    isQuietPeriod = true;
  } else {
    // We are outside the quiet period
    isQuietPeriodNoBlinkNoscroll = false;
    if ((isQuietPeriod) && (quietTimeMode == QTM_DISPLAYOFF)) {
      //Serial.println(F("Quiet time period is over: Display ON"));
      enableDisplay(true);
    }
    matrix.setIntensity(displayIntensity);
    isQuietPeriod = false;
  }
}

// Restart the ESP daily at 04:00am to resolve memory leaks or other issues
void checkRestart() {
  if ((daylyRestart) && (hour() == 4) && (minute() == 0) && (second() <= 5)) {
    Serial.println(F("Restarting now..."));
    delay(1000);
    ESP.restart();
  }
}

// Set the display brightness, taking the quiet time into account
void applyIntensity() {
  bool isDimmed = isQuietPeriod && ((quietTimeMode == QTM_DIMMED) || (quietTimeMode == QTM_DIMMED_NOSCROLL));
  matrix.setIntensity(isDimmed ? quietTimeDimlevel : displayIntensity);
}

void writeConfiguration() {
  // Save decoded message to FS file for playback on power up.
  File f = FS.open(CONFIG, "w");
  if (!f) {
    Serial.println(F("File open failed!"));
  } else {
    Serial.println(F("Saving settings now..."));
    f.println(F("APIKEY=") + owmApiKey);
    f.println(F("ntpServer=") + ntpServer);
    f.println(F("owmHttps=") + String(isOwmHttps));
    f.println(F("timeZone=") + timeZonePosix);
    f.println(F("CityID=") + geoLocation); // using CityID for backwards compatibility
    f.println(F("language=") + language);
    f.println(F("marqueeMessage=") + marqueeMessage);
    f.println(F("quietTimeStart=") + String(quietTimeStart));
    f.println(F("quietTimeEnd=") + String(quietTimeEnd));
    f.println(F("quietTimeMode=") + String(quietTimeMode));
    f.println(F("quietTimeDimlevel=") + String(quietTimeDimlevel));
    f.println(F("ledIntensity=") + String(displayIntensity));
    f.println(F("scrollSpeed=") + String(displayScrollSpeed));
    f.println(F("isFlash=") + String(flashOnSeconds));
    f.println(F("is24hour=") + String(is24hour));
    f.println(F("isPM=") + String(isPmIndicator));
    //f.println(F("isMetric=") + String(isMetric));
    f.println(F("isStatDisp=") + String(isStaticDisplay));
    f.println(F("isSysLed=") + String(isSysLed));
    f.println(F("refreshRate=") + String(refreshDataInterval));
    f.println(F("dispInterval=") + String(displayScrollingInterval));
    f.println(F("displayWidth=") + String(displayWidth));
    f.println(F("wideClockStyle=") + String(wideClockStyle));
    f.println(F("www_username=") + String(www_username));
    f.println(F("www_password=") + String(www_password));
    f.println(F("hostname=") + String(hostname));
    f.println(F("IS_BASIC_AUTH=") + String(isBasicAuth));
    f.println(F("SHOW_CITY=") + String(showCity));
    f.println(F("SHOW_CONDITION=") + String(showCondition));
    f.println(F("SHOW_HUMIDITY=") + String(showHumidity));
    f.println(F("SHOW_WIND=") + String(showWind));
    f.println(F("SHOW_PRESSURE=") + String(showPressure));
    f.println(F("SHOW_HIGHLOW=") + String(showHighLow));
    f.println(F("SHOW_DATE=") + String(showDate));
    f.println(F("SHOW_TEMP=") + String(showTemperature));
    #if COMPILE_MQTT
    f.println(F("USE_MQTT=") + String(isMqttEnabled));
    f.println(F("MqttServer=") + MqttServer);
    f.println(F("MqttPort=") + String(MqttPort));
    f.println(F("MqttTopic=") + MqttTopic);
    f.println(F("MqttUser=") + MqttAuthUser);
    f.println(F("MqttPass=") + MqttAuthPass);
    #endif
    f.println(F("themeColor=") + themeColor);
    f.println(F("presfmt=") + String(airPressureUnitCfg));
    f.println(F("windfmt=") + String(windSpeedUnitCfg));
    f.println(F("tempfmt=") + String(temperatureUnitCfg));

    Serial.println(F("Settings saved."));
  }
  f.close();

  applyConfiguration();
}

void readConfiguration() {
  if (FS.exists(CONFIG) == false) {
    Serial.println(F("Settings File does not yet exists."));
    writeConfiguration();
    return;
  }
  Serial.println(F("ReadConfigFile:"));
  File fr = FS.open(CONFIG, "r");
  String line;
  int idx;
  while (fr.available()) {
    line = fr.readStringUntil('\n');
    line.trim();
    idx = line.indexOf('=');
    if (idx <= 0) continue;
    const String key = line.substring(0, idx);
    const String value = line.substring(idx + 1);
    //print each line read, but do not print keys or passwords
    String lowerKey = key;
    lowerKey.toLowerCase();
    bool isSecret = (lowerKey.indexOf(F("key")) >= 0) || (lowerKey.indexOf(F("pass")) >= 0);
    Serial.println(key + '=' + ((isSecret && (value.length() > 0)) ? String(F("***")) : value));

    if (key == F("APIKEY")) {
      owmApiKey = value;
    }
    if (key == F("ntpServer")) {
      ntpServer = value;
    }
    if (key == F("owmHttps")) {
      isOwmHttps = value.toInt();
    }
    if (key == F("timeZone")) {
      timeZonePosix = value;
    }
    if (key == F("CityID")) {
       // using CityID for backwards compatibility
      geoLocation = value;
    }
    if (key == F("isFlash")) {
      flashOnSeconds = value.toInt();
    }
    if (key == F("is24hour")) {
      is24hour = value.toInt();
    }
    if (key == F("isPM")) {
      isPmIndicator = value.toInt();
    }
    if (key == F("wideClockStyle")) {
      wideClockStyle = value.toInt();
    }
    if (key == F("isStatDisp")) {
      isStaticDisplay = value.toInt();
    }
    if (key == F("isSysLed")) {
      isSysLed = value.toInt();
    }
    if (key == F("refreshRate")) {
      refreshDataInterval = value.toInt();
    }
    if (key == F("dispInterval")) {
      displayScrollingInterval = value.toInt();
    }
    if (key == F("displayWidth")) {
      displayWidth = value.toInt();
    }
    if (key == F("language")) {
      language = value;
    }
    if (key == F("marqueeMessage")) {
      marqueeMessage = value;
    }
    if (key == F("quietTimeMode")) {
      quietTimeMode = value.toInt();
    }
    if (key == F("quietTimeDimlevel")) {
      quietTimeDimlevel = value.toInt();
    }
    if (key == F("quietTimeStart")) {
      quietTimeStart = value.toInt();
    }
    if (key == F("quietTimeEnd")) {
      quietTimeEnd = value.toInt();
    }
    if (key == F("ledIntensity")) {
      displayIntensity = value.toInt();
    }
    if (key == F("scrollSpeed")) {
      displayScrollSpeed = value.toInt();
    }
    if (key == F("www_username")) {
      value.toCharArray(www_username, sizeof(www_username));
    }
    if (key == F("www_password")) {
      value.toCharArray(www_password, sizeof(www_password));
    }
    if (key == F("hostname")) {
      hostname = value;
    }
    if (key == F("IS_BASIC_AUTH")) {
      isBasicAuth = value.toInt();
    }
    if (key == F("SHOW_CITY")) {
      showCity = value.toInt();
    }
    if (key == F("SHOW_CONDITION")) {
      showCondition = value.toInt();
    }
    if (key == F("SHOW_HUMIDITY")) {
      showHumidity = value.toInt();
    }
    if (key == F("SHOW_WIND")) {
      showWind = value.toInt();
    }
    if (key == F("SHOW_PRESSURE")) {
      showPressure = value.toInt();
    }
    if (key == F("SHOW_HIGHLOW")) {
      showHighLow = value.toInt();
    }
    if (key == F("SHOW_DATE")) {
      showDate = value.toInt();
    }
    if (key == F("SHOW_TEMP")) {
      showTemperature = value.toInt();
    }
    #if COMPILE_MQTT
    if (key == F("USE_MQTT")) {
      isMqttEnabled = value.toInt();
    }
    if (key == F("MqttServer")) {
      MqttServer = value;
    }
    if (key == F("MqttPort")) {
      MqttPort = value.toInt();
    }
    if (key == F("MqttTopic")) {
      MqttTopic = value;
    }
    if (key == F("MqttUser")) {
      MqttAuthUser = value;
    }
    if (key == F("MqttPass")) {
      MqttAuthPass = value;
    }
    #endif
    if (key == F("themeColor")) {
      themeColor = value;
    }
    if (key == F("presfmt")) {
      airPressureUnitCfg = value.toInt();
    }
    if (key == F("windfmt")) {
      windSpeedUnitCfg = value.toInt();
    }
    if (key == F("tempfmt")) {
      temperatureUnitCfg = value.toInt();
    }
  }
  fr.close();
  Serial.println(F("ReadConfigFile EOF"));
  validateConfiguration();
  applyConfiguration();
}

static bool isInRange(int value, int minValue, int maxValue) {
  return (value >= minValue) && (value <= maxValue);
}

// Correct all settings that are out of range; both the web page and the config file can contain wrong values
void validateConfiguration() {
  displayIntensity = constrain(displayIntensity, 0, 15);
  quietTimeDimlevel = constrain(quietTimeDimlevel, 0, 15);
  displayWidth = constrain(displayWidth, 4, 32);
  displayScrollSpeed = constrain(displayScrollSpeed, 5, 100);
  displayScrollingInterval = constrain(displayScrollingInterval, 1, 10);
  if (!isInRange(refreshDataInterval, 5, 60)) refreshDataInterval = 15;
  if (!isInRange(wideClockStyle, WIDE_CLOCK_STYLE_FIRST, WIDE_CLOCK_STYLE_LAST)) wideClockStyle = WIDE_CLOCK_STYLE_HHMM;
  if (!isInRange(temperatureUnitCfg, 0, TU_MAX-1)) temperatureUnitCfg = TU_CELSIUS;
  if (!isInRange(windSpeedUnitCfg, 0, WSU_MAX-1)) windSpeedUnitCfg = WSU_MPS;
  if (!isInRange(airPressureUnitCfg, 0, APU_MAX-1)) airPressureUnitCfg = APU_MBAR;
  if (!isInRange(quietTimeMode, QTM_DISABLED, QTM_DIMMED_NOSCROLL)) quietTimeMode = QTM_DISABLED;
  if (!isInRange(quietTimeStart, 0, TIME_HHMM(24,0)-1)) quietTimeStart = -1;
  if (!isInRange(quietTimeEnd, 0, TIME_HHMM(24,0)-1)) quietTimeEnd = -1;
  #if COMPILE_MQTT
  if (!isInRange(MqttPort, 1, 65535)) MqttPort = 1883;
  #endif

  // unknown language becomes English
  language = getLanguageCode(getLanguageIdFromCode(language.c_str()));

  // the theme is part of a stylesheet URL: only accept the known names
  bool isValid = (themeColor.length() > 0);
  for (unsigned int i = 0; i < themeColor.length(); i++) {
    if (!isalnum(themeColor[i]) && (themeColor[i] != '-')) isValid = false;
  }
  if (!isValid || (String(FPSTR(webColorThemes)).indexOf('>' + themeColor + '<') < 0)) themeColor = F("blue-grey");

  // hostname: letters, digits and hyphen, not starting or ending with a hyphen. Empty: setup() creates the default
  String name;
  for (unsigned int i = 0; (i < hostname.length()) && (name.length() < 24); i++) {
    char ch = hostname[i];
    if (isalnum(ch) || ((ch == '-') && (name.length() > 0))) name += (char)toupper(ch);
  }
  while (name.endsWith("-")) name.remove(name.length() - 1);
  hostname = name;
}

// Activate the settings
void applyConfiguration() {
  // number of characters that fit on display
  displayWidthChars = (displayWidth * 8) / font_width;
  if (now() > TIME_VALID_MIN) {
    lastDisplayScrollTimestamp = now() - displayScrollingInterval*60 + 5;
  }
  applyIntensity();
  set_posixTimeZone(timeZonePosix.c_str());
  weatherClient.setUseHttps(isOwmHttps);
  weatherClient.setWeatherApiKey(owmApiKey);
  weatherClient.setGeoLocation(geoLocation);
  #if COMPILE_MQTT
  mqttClient.updateMqttClient(MqttServer, MqttPort, MqttTopic, MqttAuthUser, MqttAuthPass);
  #endif
  language_id = getLanguageIdFromCode(language.c_str());
  setCurrentLanguageId(language_id);
  Serial.printf_P(PSTR("Language set to %s (%s)\n"), getLanguageName(language_id), getLanguageCode(language_id));
  weatherClient.setLanguage(language);
  ntpServer = String(set_ntpServerName(ntpServer.c_str()));
  // USA Imperial date format is determined from configuration: lang=EN & clock=12h & temp=F
  isUsImperial = (language_id == LANG_EN) && !is24hour && (temperatureUnitCfg == TU_FAHRENHEIT);
}

void scrollMessageSetup(const String &msg) {
  scrlMsg = utf8ToCP437(msg); // convert UTF-8 to CP437
  scrlMsgLen = (int)scrlMsg.length();
  //scrlPixTotal = (font_width * (int)msg.length() + (matrix.width() - 1) - font_space);
  scrlPixTotal = font_width * scrlMsgLen + matrix.width();
  scrlPixY = (matrix.height() - 8) / 2; // center the text vertically
  scrlPixIdx = 0;
  scrlBusy = true;
  SCHEDULE_INTERVAL_START(scrlPixelLastTime,100);
}

// Call this every <displayScrollSpeed> ms
void scrollMessageNext() {
  if (scrlBusy) {
    int msgIdx = scrlPixIdx / font_width;
    int x = (matrix.width() - 1) - (scrlPixIdx % font_width);
    matrix.fillScreen(CLEARSCREEN);
    while (((x + font_width - font_space) >= 0) && msgIdx >= 0) {
      if (msgIdx < scrlMsgLen) {
        matrix.drawChar(x, scrlPixY, scrlMsg[msgIdx], 1/*FGcolor*/, 0/*BGcolor*/, 1/*sizefactor*/);
      }
      msgIdx--;
      x -= font_width;
    }
    // TODO: perform matrix.write() on HW timer interrupt for more exact timings
    matrix.write(); // Send bitmap to display
    scrlPixIdx++;
  }
  scrlBusy = scrlPixIdx < scrlPixTotal;
}

void scrollMessageWait(const String &message) {
  const String msg = utf8ToCP437(message);
  int msgLen = (int)msg.length();
  int pixTotal = font_width * msgLen + matrix.width();
  for (int i = 0; i < pixTotal; i++) {
    if (isWebserverEnabled) {
      server.handleClient();
    }
    if (isOTAenabled) {
      ArduinoOTA.handle();
    }
    matrix.fillScreen(CLEARSCREEN);

    int letter = i / font_width;
    int x = (matrix.width() - 1) - (i % font_width);
    int y = (matrix.height() - 8) / 2; // center the text vertically

    while (((x + font_width - font_space) >= 0) && letter >= 0) {
      if (letter < msgLen) {
        matrix.drawChar(x, y, msg[letter], 1/*FGcolor*/, 0/*BGcolor*/, 1/*sizefactor*/);
      }

      letter--;
      x -= font_width;
    }

    matrix.write(); // Send bitmap to display
    delay(displayScrollSpeed);
  }
  matrix.setCursor(0, 0);
}

bool staticDisplaySetupSingle(const String &message) {
  const String msg = utf8ToCP437(message);
  if (isStaticDisplay &&
      (msg.length() > 0) &&
      ((int)msg.length() <= displayWidthChars))
  {
    // msg fits on one screen : no scroll necessary
    matrix.fillScreen(CLEARSCREEN);
    centerPrint(msg, false);
    SCHEDULE_INTERVAL_START(staticDisplayLastTime,0);
    isStaticDisplayBusy = true;
    isStaticDisplayNew = true;
    return true;
  } else {
    return false;
  }
}

void staticDisplaySetup(void) {
  if (isStaticDisplayNew && !isStaticDisplayBusy) {
    isStaticDisplayBusy = true;
    SCHEDULE_INTERVAL_START(staticDisplayLastTime,0);
    staticDisplayNext();
  }
}

void staticDisplayNext(void) {
  if (isStaticDisplayBusy) {
    // find (next) fitting message (too long messages will not be shown)
    while (staticDisplayIdxOut < staticDisplayIdx) {
      int len = staticDisplay[staticDisplayIdxOut].length();
      if (len > 0 && len <= displayWidthChars) break;
      staticDisplayIdxOut++;
    }

    if (staticDisplayIdxOut < staticDisplayIdx) {
      // msg fits on one screen : no scroll necessary
      matrix.fillScreen(CLEARSCREEN);
      centerPrint(staticDisplay[staticDisplayIdxOut], false);
      staticDisplayIdxOut++;
    } else {
      // at end of list: reset and continue
      staticDisplayIdx = 0;
      staticDisplayIdxOut = 0;
      isStaticDisplayNew = false;
      isStaticDisplayBusy = false;
    }
  }
}

// Show message on display, without scrolling. The message must be in CP437 encoding, see utf8ToCP437()
void centerPrint(const String &msg, bool extraStuff) {
  int x = (matrix.width() - (int)msg.length() * font_width) / 2;
  if (x < 0) {
    Serial.printf_P(PSTR("Error: centerPrint msg too large! len=%u:%s\n"), msg.length(), msg.c_str());
    x = 0; // show the first part
  }

  // Print the static portions of the display before the main Message
  if (extraStuff) {
    if (!is24hour && isPmIndicator && isPM()) {
      // Place PM indicator pixel at right edge, bottom line of digits
      matrix.drawPixel(matrix.width() - 1, 6, HIGH);
    }
  }

  matrix.setCursor(x, 0);
  matrix.print(msg);

  matrix.write();
}


String EncodeHtmlSpecialChars(const String &msg)
{
  return EncodeHtmlSpecialChars(msg.c_str());
}

String EncodeHtmlSpecialChars(const char *msg)
{
  String encoded;
  int inIdx;
  char ch;
  const int inLen = strlen(msg);
  //Serial.printf_P(PSTR("EncodeHTML in:  %s\n"), msg);
  encoded.reserve(inLen+128);
  for (inIdx=0; inIdx < inLen; inIdx++) {
    ch = msg[inIdx];
    if (ch < ' ') continue; // skip all non printable chars
    if ( ch == '\'' || ch == '"' || ch == '<' || ch == '>' || ch == '&')
    {
      // convert character to "&#<decimal>;"
      encoded += '&';
      encoded += '#';
      encoded += (int)ch;
      encoded += ';';
    }
    else {
      encoded += ch;
    }
  }
  //Serial.printf_P(PSTR("EncodeHTML out: %s\n"), encoded.c_str());
  return encoded;
}


String EncodeUrlSpecialChars(const char *msg)
{
const static char special[] = {'\x20','\x22','\x23','\x24','\x25','\x26','\x2B','\x3B','\x3C','\x3D','\x3E','\x3F','\x40'};
  String encoded;
  int inIdx;
  char ch, hex;
  bool convert;
  const int inLen = strlen(msg);
  //Serial.printf_P(PSTR("EncodeURL in:  %s\n"), msg);
  encoded.reserve(inLen+128);

  for (inIdx=0; inIdx < inLen; inIdx++) {
    ch = msg[inIdx];
    convert = false;
    if (ch < ' ') {
      convert = true; // this includes 0x80-0xFF !
    }
    // find ch in table
    for (int i=0; i < (int)sizeof(special) && !convert; i++) {
      if (special[i] == ch) convert = true;
    }
    if (convert) {
      // convert character to "%HEX"
      encoded += '%';
      hex = (ch >> 4) & 0x0F;
      hex += '0';
      if (hex > '9') hex += 7;
      encoded += hex;
      hex = ch & 0x0F;
      hex += '0';
      if (hex > '9') hex += 7;
      encoded += hex;
    }
    else {
      encoded += ch;
    }
  }
  //Serial.printf_P(PSTR("EncodeURL out: %s\n"), encoded.c_str());
  return encoded;
}
