//FROM: https://github.com/Qrome/marquee-scroller/pull/265
/**
 * Copyright (c) 2023 Michael Dawson
 * Copyright (c) 2025 rob040@users.github.com
 * This code is licensed under MIT license (see LICENSE.txt for details)
 *
 * Source: PubSub example, https://github.com/Qrome/marquee-scroller/pull/265
 */

#include "MqttClient.h"

static char lastMqttMessage[MQTT_MAX_MESSAGE_LEN];

// Queue of received messages that have not been displayed yet
static char newMessages[MQTT_MESSAGE_QUEUE_LEN][MQTT_MAX_MESSAGE_LEN];
static uint8_t newMessagesHead;  // index of oldest message
static uint8_t newMessagesCount;

static void callback(char* topic, uint8_t* message, size_t length) {
  (void)topic; // unused argument
  if (length >= sizeof(lastMqttMessage))
    length = sizeof(lastMqttMessage)-1;
  memcpy(lastMqttMessage, message, length);
  lastMqttMessage[length] = 0;
  if (lastMqttMessage[0] == 0) return; // empty message only clears the last message

  if (newMessagesCount >= MQTT_MESSAGE_QUEUE_LEN) {
    // queue is full: drop the oldest message
    newMessagesHead = (newMessagesHead + 1) % MQTT_MESSAGE_QUEUE_LEN;
    newMessagesCount--;
  }
  strcpy(newMessages[(newMessagesHead + newMessagesCount) % MQTT_MESSAGE_QUEUE_LEN], lastMqttMessage);
  newMessagesCount++;
}

MqttClient::MqttClient(const String &passedServer, int port, const String &passedTopic, const String &passedAuthUser, const String &passedAuthPass):
  client("", 0, callback, wclient) {
  client.setSocketTimeout(2); // seconds; default is 15
  client.setBufferSize(640);  // status message does not fit in the default 256 bytes
  updateMqttClient(passedServer, port, passedTopic, passedAuthUser, passedAuthPass);
}

void MqttClient::updateMqttClient(const String &passedServer, int port, const String &passedTopic, const String &passedAuthUser, const String &passedAuthPass) {
  this->port = port;
  passedServer.toCharArray(server, MAX_SERVERNAME_LEN);
  passedTopic.toCharArray(topic, MAX_TOPIC_LEN);
  passedAuthUser.toCharArray(authUser, sizeof(authUser));
  passedAuthPass.toCharArray(authPass, sizeof(authPass));
  client.setServer(server, port);
  if (client.connected()) client.disconnect();
  failMessage[0] = 0;
  lastMqttMessage[0] = 0;
  newMessagesHead = newMessagesCount = 0;
  reconnectDelay = 0;
}

char* MqttClient::getLastMqttMessage() {
  if (strlen(lastMqttMessage) != 0) {
    return lastMqttMessage;
  }
  return (char*)"";
}

// Get the oldest message that was not displayed yet, returns false when there is none
bool MqttClient::getNewMqttMessage(String &message) {
  if (newMessagesCount == 0) return false;
  message = newMessages[newMessagesHead];
  newMessagesHead = (newMessagesHead + 1) % MQTT_MESSAGE_QUEUE_LEN;
  newMessagesCount--;
  return true;
}

String MqttClient::getError() {
  return failMessage;
}

void MqttClient::connect() {
  bool connectstatus;
  char client_id[20];
  // NOTE: the connect client-ID MUST be unique on the MQTT server
  // Here we use the ESP Chip ID to make it unique
  snprintf_P(client_id, sizeof(client_id), PSTR("marquee-%08X"), ESP.getChipId());
  Serial.println(F("MQTT (Re-)connect"));
  wclient.setTimeout(MQTT_CONNECT_TIMEOUT_MS);
  if (strlen(authUser) > 0) {
    connectstatus = client.connect(client_id, authUser, authPass);
  } else {
    connectstatus = client.connect(client_id);
  }
  if (connectstatus) {
    failMessage[0] = 0;
    reconnectDelay = MQTT_RECONNECT_MIN_MS;
    if (!client.subscribe(topic)) {
      snprintf_P(failMessage, sizeof(failMessage), PSTR("MQTT Failed to connect to topic: %s"), topic);
      Serial.println(failMessage);
    } else {
      Serial.printf_P(PSTR("MQTT connected and subscribed to: %s\n"), topic);
    }
  } else {
    snprintf_P(failMessage, sizeof(failMessage), PSTR("MQTT Failed to connect to: %s:%d, reason: %d"), server, port, client.state());
    Serial.println(failMessage);
    // back off: a connection attempt may block the display for a few seconds
    reconnectDelay = (reconnectDelay == 0) ? MQTT_RECONNECT_MIN_MS : reconnectDelay * 2;
    if (reconnectDelay > MQTT_RECONNECT_MAX_MS) reconnectDelay = MQTT_RECONNECT_MAX_MS;
  }
  lastConnectAttempt = millis();
}

// Call this as often as possible, to receive messages and to keep the connection alive.
// allowConnect: set false when it is inconvenient to block on a connection attempt, e.g. while scrolling
void MqttClient::loop(bool allowConnect) {
  if (client.connected()) {
    client.loop();
  } else if (allowConnect && (server[0] != 0) &&
             ((reconnectDelay == 0) || ((millis() - lastConnectAttempt) >= reconnectDelay))) {
    connect();
  }
}
