#include <Arduino.h>
#include <WiFi.h>
#include <PubSubClient.h>
#include <string.h>
#include "config.h"

// 复制 config.example.h 为 config.h，并在本地填写网络配置。
const char *wifiSsid = WIFI_SSID;
const char *wifiPassword = WIFI_PASSWORD;

// 填电脑的 IPv4 地址，不是 ESP32 自己的 IP
const char *mqttHost = MQTT_HOST;
const uint16_t mqttPort = 1883;

const char *telemetryTopic = "smartfarm/device01/telemetry";
const char *commandTopic = "smartfarm/device01/command";
const char *eventTopic = "smartfarm/device01/event";

WiFiClient wifiClient;
PubSubClient mqttClient(wifiClient);

unsigned long lastConnectAttempt = 0;

// STM32 发来的一行消息暂存在这里
char stm32Line[128];
size_t stm32LineLength = 0;

// 一行太长时，丢弃整行，直到遇到换行符
bool stm32LineOverflow = false;

// 收到订阅消息时调用
void onMqttMessage(char *topic, byte *payload, unsigned int length)
{
    Serial.print("收到主题: ");
    Serial.println(topic);

    Serial.print("收到消息: ");
    Serial.write(payload, length);
    Serial.println();

    // 只转发 command 主题
    if (strcmp(topic, commandTopic) != 0) {
        return;
    }

    // 限制长度，并拒绝消息内部的换行，避免一条命令被拆成多行
    if (length == 0 || length > 128) {
        Serial.println("命令长度无效，未转发");
        return;
    }

    for (unsigned int i = 0; i < length; i++) {
        if (payload[i] == '\n' || payload[i] == '\r' || payload[i] == '\0') {
            Serial.println("命令包含非法换行或空字符，未转发");
            return;
        }
    }

    size_t sent = Serial2.write(payload, length);
    if (sent != length) {
        Serial.println("UART 命令正文发送不完整");
        return;
    }

    if (Serial2.write('\n') != 1) {
        Serial.println("UART 换行符发送失败");
        return;
    }

    Serial.println("命令已转发到 STM32 UART");
}

void readStm32Messages()
{
    while (Serial2.available() > 0) {
        char ch = static_cast<char>(Serial2.read());

        if (ch == '\n') {
            if (stm32LineOverflow) {
                Serial.println("STM32 消息过长，已丢弃");
            } else if (stm32LineLength > 0) {
                stm32Line[stm32LineLength] = '\0';

                Serial.print("收到 STM32 消息: ");
                Serial.println(stm32Line);

                if (!mqttClient.connected()) {
                    Serial.println("MQTT 未连接，本条消息未发送");
                } else if (mqttClient.publish(eventTopic, stm32Line)) {
                    Serial.println("已发布到 event 主题");
                } else {
                    Serial.println("发布失败");
                }
            }

            // 准备接收下一条
            stm32LineLength = 0;
            stm32LineOverflow = false;
        }
        else if (ch == '\r') {
            // 兼容以 \r\n 结尾的消息
            continue;
        }
        else if (!stm32LineOverflow) {
            if (stm32LineLength < sizeof(stm32Line) - 1) {
                stm32Line[stm32LineLength++] = ch;
            } else {
                stm32LineOverflow = true;
            }
        }
    }
}


void setup()
{
    Serial.begin(115200);
    delay(1000);
    // 波特率和 STM32 USART3 保持一致
    // ESP32 GPIO16 接收，GPIO17 发送
    Serial2.begin(9600, SERIAL_8N1, 16, 17);
    Serial.println("Serial2 已启动，等待 STM32 消息");

    WiFi.mode(WIFI_STA);
    WiFi.begin(wifiSsid, wifiPassword);
    Serial.println("正在连接 Wi-Fi...");

    mqttClient.setServer(mqttHost, mqttPort);
    mqttClient.setCallback(onMqttMessage);
}

void loop()
{
    readStm32Messages();
    if (WiFi.status() != WL_CONNECTED)
    {
        delay(100);
        return;
    }

    if (!mqttClient.connected())
    {
        // 每隔约 5 秒尝试一次，避免不停重连
        if (millis() - lastConnectAttempt >= 5000)
        {
            lastConnectAttempt = millis();
            Serial.println("正在连接 MQTT...");

            if (mqttClient.connect("smartfarm-esp32-test"))
            {
                Serial.println("MQTT 已连接");

                if (mqttClient.subscribe(commandTopic))
                {
                    Serial.println("命令主题订阅成功");
                }
                else
                {
                    Serial.println("命令主题订阅失败");
                }
            }
            else
            {
                Serial.print("MQTT 连接失败，状态码: ");
                Serial.println(mqttClient.state());
            }
        }

        delay(100);
        return;
    }

    // 维持 MQTT 连接并处理收到的消息
    mqttClient.loop();

   
}
