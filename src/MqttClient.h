/**
 * Copyright (c) 2023 Michael Dawson
 * Copyright (c) 2025 rob040@users.github.com
 * This code is licensed under MIT license (see LICENSE.txt for details)
 */

#pragma once
#include <ESP8266WiFi.h>
#include <ESP8266HTTPClient.h>
#include <WiFiClient.h>
#include <PubSubClient.h>

#define MAX_TOPIC_LEN 128
#define MAX_SERVERNAME_LEN 64  // the web form allows 60 characters
#define MAX_USRPW_LEN  64
#define MQTT_MAX_MESSAGE_LEN 128
#define MQTT_MESSAGE_QUEUE_LEN 4   // number of new messages that can wait to be displayed
#define MQTT_RECONNECT_MIN_MS  5000UL    // first reconnect delay, doubles on every failure...
#define MQTT_RECONNECT_MAX_MS  300000UL  // ...up to this delay
#define MQTT_CONNECT_TIMEOUT_MS 2000     // limits the time that the display stalls when the server is unreachable

class MqttClient {

  private:
    WiFiClient wclient;
    //n.u. String lastMessage;
    PubSubClient client;
    char topic[MAX_TOPIC_LEN];
    char server[MAX_SERVERNAME_LEN];
    char authUser[MAX_USRPW_LEN];
    char authPass[MAX_USRPW_LEN];
    char failMessage[MAX_TOPIC_LEN + 100];
    int port = 0;
    unsigned long lastConnectAttempt = 0;
    unsigned long reconnectDelay = 0; // 0: connect immediately

    void connect();

  public:
    MqttClient(const String &passedServer, int port, const String &passedTopic, const String &authUser = "", const String &authPass = "");
    String getError();
    char* getLastMqttMessage();
    bool getNewMqttMessage(String &message);
    void updateMqttClient(const String &passedServer, int port, const String &passedTopic, const String &authUser = "", const String &authPass = "");

    void loop(bool allowConnect);

    bool connected() { return client.connected(); };
    bool publish(const char* topic, const char* payload) { return client.publish(topic, payload);};
    bool subscribe(const char* topic) { return client.subscribe(topic); };

};
