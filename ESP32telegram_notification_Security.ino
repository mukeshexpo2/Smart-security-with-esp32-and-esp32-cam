/********* ESP32 SMART SECURITY CONTROLLER (Telegram Button Control vFinal) *********/
#include <WiFi.h>
#include <HTTPClient.h>
#include <WiFiClientSecure.h>
#include <UniversalTelegramBot.h>

/* ========= Wi-Fi ========= */
const char* ssid     = "****************";
const char* password = "***************";

/* ========= Telegram ========= */
#define BOTtoken  "8240587412:AAHmAZjHTPCCECP**********"
#define CHAT_ID   "56*********"
WiFiClientSecure tgClient;
UniversalTelegramBot bot(BOTtoken, tgClient);

/* ========= ESP32-CAM URL ========= */
const char* camURL = "http://10.224.96.53"; // change it as according to your Esp32 cam

/* ========= Pins (Mukesh’s fixed config) ========= */
#define PIR_PIN     4
#define GAS_PIN     34
#define FLAME_PIN   35
#define BUZZER_PIN  25
#define LED_PIN     2

/* ========= Tunables ========= */
const int   GAS_THRESHOLD   = 1500;
const int   FLAME_THRESHOLD = 200;
const ulong DEBOUNCE_MS     = 8000;

/* ========= State ========= */
bool sendNotification = true;
bool captureImage     = true;
bool restartingNow    = false;   // ✅ FIX: prevents restart loop

unsigned long lastTriggerMs      = 0;
unsigned long lastTelegramPollMs = 0;

/* ========= Keyboard JSON ========= */
const String KB_SHOW =
  "[[\"🟢 Notifications ON\",\"🔕 Notifications OFF\"],"
  "[\"📷 Photos ON\",\"🚫 Photos OFF\"],"
  "[\"📊 Status\",\"🧪 Test\"],"
  "[\"📶 Check Wi-Fi\",\"📸 Ping Camera\"],"
  "[\"🔄 Restart Controller\",\"♻️ Restart Camera\"],"
  "[\"🙈 Hide Keyboard\"]]";

/* ========= Helpers ========= */
void beep(int onMs=200,int offMs=0){
  digitalWrite(BUZZER_PIN, HIGH); delay(onMs);
  digitalWrite(BUZZER_PIN, LOW);  if(offMs) delay(offMs);
}
void setLedByWiFi(){
  digitalWrite(LED_PIN, WiFi.status()==WL_CONNECTED ? HIGH : LOW);
}

/* ---------- Telegram send wrapper ---------- */
void sendTelegram(const String& msg){
  if(!sendNotification) return;
  bot.sendMessageWithReplyKeyboard(CHAT_ID, msg, "", KB_SHOW, true);
}

/* ---------- Trigger ESP32-CAM photo ---------- */
bool triggerCamera(const String& event){
  if(!captureImage) return false;
  if(WiFi.status()!=WL_CONNECTED) return false;

  WiFiClient client;
  HTTPClient http;
  String url = String(camURL) + "/trigger?event=" + event;
  http.setTimeout(10000);
  if(!http.begin(client, url)) return false;
  int code = http.GET();
  http.end();
  return (code > 0);
}

/* ---------- Network utilities ---------- */
String wifiQualityStr(){
  int32_t rssi = WiFi.RSSI();
  int quality = constrain(2*(rssi+100),0,100);
  char buf[64];
  snprintf(buf,sizeof(buf),
           "📶 Wi-Fi: %ddBm (~%d%%)\nIP: %s",
           (int)rssi, quality,
           WiFi.localIP().toString().c_str());
  return String(buf);
}

String pingCamera(){
  if(WiFi.status()!=WL_CONNECTED) return "⚠️ Not connected to Wi-Fi.";
  WiFiClient client;
  HTTPClient http;
  String url = String(camURL) + "/status";
  http.setTimeout(5000);
  if(!http.begin(client, url)) return "⚠️ http.begin failed";
  int code = http.GET();
  http.end();
  if(code==200) return "✅ Camera reachable";
  return "⚠️ Camera not responding";
}

String requestCamRestart(){
  WiFiClient client;
  HTTPClient http;
  String url = String(camURL) + "/restart";
  if(!http.begin(client, url)) return "⚠️ Camera restart failed";
  int code = http.GET();
  http.end();
  return (code>0) ? "♻️ Camera restart requested" : "⚠️ Camera restart failed";
}

/* ========= Telegram command handling ========= */
void showKeyboard(){
  bot.sendMessageWithReplyKeyboard(CHAT_ID,"⌨️ Keyboard shown.","",KB_SHOW,true);
}

void hideKeyboard(){
  String hideJson = "{\"remove_keyboard\":true}";
  bot.sendMessageWithReplyKeyboard(
    CHAT_ID,
    "🙈 Keyboard hidden. Type /show to bring back.",
    "",
    hideJson,
    true
  );
}

void sendStatus(){
  String msg = "📊 *System Status*\n";
  msg += "Notifications: " + String(sendNotification?"ON":"OFF") + "\n";
  msg += "Photo Capture: " + String(captureImage?"ON":"OFF") + "\n";
  msg += wifiQualityStr();
  bot.sendMessageWithReplyKeyboard(CHAT_ID,msg,"Markdown",KB_SHOW,true);
}

void handleTelegram(){
  int n = bot.getUpdates(bot.last_message_received + 1);
  for(int i=0;i<n;i++){
    if(bot.messages[i].chat_id != CHAT_ID) continue;
    String text = bot.messages[i].text;
    text.trim();

    if(text=="🟢 Notifications ON"){
      sendNotification=true;
    }
    else if(text=="🔕 Notifications OFF"){
      sendNotification=false;
    }
    else if(text=="📷 Photos ON"){
      captureImage=true;
    }
    else if(text=="🚫 Photos OFF"){
      captureImage=false;
    }
    else if(text=="📊 Status"){
      sendStatus();
    }
    else if(text=="🧪 Test"){
      beep();
      sendTelegram("🧪 Test Trigger");
      triggerCamera("test");
    }
    else if(text=="📶 Check Wi-Fi"){
      bot.sendMessageWithReplyKeyboard(CHAT_ID,wifiQualityStr(),"",KB_SHOW,true);
    }
    else if(text=="📸 Ping Camera"){
      bot.sendMessageWithReplyKeyboard(CHAT_ID,pingCamera(),"",KB_SHOW,true);
    }

    // ✅ FIXED RESTART (ONLY CHANGE)
    else if((text=="🔄 Restart Controller") && !restartingNow){
      restartingNow = true;
      bot.sendMessageWithReplyKeyboard(
        CHAT_ID,
        "🔄 Restarting controller now…\n⏳ Please wait 10 seconds.",
        "",
        KB_SHOW,
        true
      );
      delay(1500);
      ESP.restart();
    }

    else if(text=="♻️ Restart Camera"){
      bot.sendMessageWithReplyKeyboard(CHAT_ID,requestCamRestart(),"",KB_SHOW,true);
    }
    else if(text=="🙈 Hide Keyboard"){
      hideKeyboard();
    }
    else if(text=="/show"){
      showKeyboard();
    }
  }
}

/* ========= Setup ========= */
void setup(){
  Serial.begin(115200);

  pinMode(PIR_PIN, INPUT);
  pinMode(GAS_PIN, INPUT);
  pinMode(FLAME_PIN, INPUT);
  pinMode(BUZZER_PIN, OUTPUT);
  pinMode(LED_PIN, OUTPUT);

  WiFi.mode(WIFI_STA);
  WiFi.begin(ssid,password);
  WiFi.setSleep(false);
  while(WiFi.status()!=WL_CONNECTED){
    delay(400);
  }

  tgClient.setInsecure();
  bot.getUpdates(0);     // ✅ flush old messages

  showKeyboard();
  sendTelegram("✅ Controller online.\n" + wifiQualityStr());
}

/* ========= Loop ========= */
void loop(){
  setLedByWiFi();

  int pir   = digitalRead(PIR_PIN);
  int gas   = analogRead(GAS_PIN);
  int flame = analogRead(FLAME_PIN);
  Serial.print("PIR: ");
 Serial.print(pir == HIGH ? "MOTION" : "NO MOTION");
 Serial.print(" | GAS: ");
 Serial.print(gas);
 Serial.print(" | FLAME: ");
 Serial.println(flame);

  bool debounce = (millis()-lastTriggerMs) < DEBOUNCE_MS;

  if(!debounce && pir==HIGH){
    beep();
    sendTelegram("🚶 Motion detected");
    triggerCamera("pir");
    lastTriggerMs = millis();
  }

  if(!debounce && gas > GAS_THRESHOLD){
    beep();
    sendTelegram("💨 Gas leak detected");
    triggerCamera("gas");
    lastTriggerMs = millis();
  }

  if(!debounce && flame < FLAME_THRESHOLD){
    beep();
    sendTelegram("🔥 Flame detected");
    triggerCamera("flame");
    lastTriggerMs = millis();
  }

  if(millis()-lastTelegramPollMs > 2000){
    handleTelegram();
    lastTelegramPollMs = millis();
  }

  delay(120);
}
