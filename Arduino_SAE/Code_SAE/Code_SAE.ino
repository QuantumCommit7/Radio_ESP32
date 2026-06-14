#include <VS1053.h>
#include <WiFi.h>
#include <WiFiManager.h>
#include <ESP32_VS1053_Stream.h>
#include <PubSubClient.h>

#define VS1053_CS    32
#define VS1053_DCS   33
#define VS1053_DREQ  15

int volume  = 80;
int bass    = 0;
int treble  = 0;

#define NOMBRECHAINES 4
int chaine = 0;
const char* stations[] = {
  "http://lyon1ere.ice.infomaniak.ch/lyon1ere-high.mp3",
  "https://icecast.radiofrance.fr/franceculture-midfi.mp3",
  "https://icecast.radiofrance.fr/franceculture-midfi.mp3",
  "https://rcf.streamakaci.com/cheriefm1.mp3",
};

const char* mqtt_server = "broker.mqtt-dashboard.com";

ESP32_VS1053_Stream radio;
VS1053 player(VS1053_CS, VS1053_DCS, VS1053_DREQ);
WiFiClient espClient;
PubSubClient client(espClient);

void publishInfos() {
  client.publish("webradio/info/volume", String(volume).c_str());
  client.publish("webradio/info/bass", String(bass).c_str());
  client.publish("webradio/info/treble", String(treble).c_str());
  client.publish("webradio/info/chaine", stations[chaine]);
  client.publish("tptest/s3/schneider", String(volume).c_str());
}

void setTone() {
  uint8_t toneValues[4] = {
    (uint8_t)treble, 2,
    (uint8_t)bass, 5
  };
  radio.setTone(toneValues);
}

int spatial_level = 0;
void setSpatialisation(int level) {
  uint16_t mode = player.readRegister(0x00);
  mode &= ~(0x0090);
  switch (level) {
    case 0: break;
    case 1: mode |= 0x0010; break;
    case 2: mode |= 0x0080; break;
    case 3: mode |= 0x0090; break;
  }
  player.writeRegister(0x00, mode);
}

void handleCommande(String cmd) {
  if (cmd == "n") {
    radio.stopSong();
    chaine = (chaine + 1) % NOMBRECHAINES;
    radio.connectToHost(stations[chaine]);
    Serial.println("Chaine suivante : " + String(stations[chaine]));
  }
  else if (cmd == "v") {
    radio.stopSong();
    chaine = (chaine - 1 + NOMBRECHAINES) % NOMBRECHAINES;
    radio.connectToHost(stations[chaine]);
    Serial.println("Chaine precedente : " + String(stations[chaine]));
  }
  else if (cmd == "y") { volume = min(100, volume + 5); radio.setVolume(volume); Serial.println("Volume : " + String(volume)); }
  else if (cmd == "x") { volume = min(100, volume = 75); radio.setVolume(volume); Serial.println("Volume : " + String(volume)); }
  else if (cmd == "b") { volume = max(0,   volume - 5); radio.setVolume(volume); Serial.println("Volume : " + String(volume)); }
  else if (cmd == "g") { bass   = min(15,  bass   + 1); setTone(); Serial.println("Bass : " + String(bass)); }
  else if (cmd == "f") { bass   = max(0,   bass   - 1); setTone(); Serial.println("Bass : " + String(bass)); }
  else if (cmd == "j") { treble = min(7,   treble + 1); setTone(); Serial.println("Treble : " + String(treble)); }
  else if (cmd == "h") { treble = max(0,   treble - 1); setTone(); Serial.println("Treble : " + String(treble)); }
  else if (cmd == "d") { bass = 0; treble = 0; setTone(); Serial.println("Tonalite defaut"); }
  else if (cmd == "s") {
    spatial_level = (spatial_level + 1) % 4;
    setSpatialisation(spatial_level);
    Serial.println("Spatialisation : " + String(spatial_level));
  }
  publishInfos();
}

void callback(char* topic, byte* payload, unsigned int length) {
  String cmd = "";
  for (int i = 0; i < length; i++) cmd += (char)payload[i];
  Serial.println("MQTT recu : " + cmd);

  if (String(topic) == "webradio/url") {
    Serial.println("Connexion URL : " + cmd);
    radio.connectToHost(cmd.c_str());
  } else {
    handleCommande(cmd);
  }
}

void reconnect() {
  while (!client.connected()) {
    Serial.print("Connexion MQTT...");
    String clientId = "ESP32Radio-" + String(random(0xffff), HEX);
    if (client.connect(clientId.c_str())) {
      Serial.println("connecte !");
      client.subscribe("webradio/commande");
      client.subscribe("webradio/url");
    } else {
      Serial.print("echec, rc=");
      Serial.print(client.state());
      Serial.println(" - nouvel essai dans 5 sec");
      delay(5000);
    }
  }
}

void setup() {
  Serial.begin(115200);
  Serial.println("\nRadio WiFi - V_PGM_8");

  
  WiFi.mode(WIFI_STA);
  WiFiManager wm;
  bool res = wm.autoConnect("WebRadio_AP", "password");
  if (!res) {
    Serial.println("Echec WiFi — redemarrage...");
    ESP.restart();
  } else {
    Serial.println("WiFi connecte — IP: " + WiFi.localIP().toString());
  }

  client.setServer("10.3.141.3", 1833);
  client.setCallback(callback);

  SPI.begin();
  radio.startDecoder(VS1053_CS, VS1053_DCS, VS1053_DREQ);
  radio.setVolume(volume);
  Serial.println("Connexion a : " + String(stations[chaine]));
  radio.connectToHost(stations[chaine]);
  
  delay(2000);
  publishInfos();
}

void loop() {
  if (!client.connected()) reconnect();
  client.loop();
  radio.loop();

  if (Serial.available()) {
    char c = Serial.read();
    handleCommande(String(c));
  }
}