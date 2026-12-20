// BİZ DE BİRİLERİYİZ - buton kutusu yazılımı (ESP32)
// 2. kutuya yüklerken aşağıdaki KUTU_NO'yu 2 yap.

#include <esp_arduino_version.h>
#include <BLEDevice.h>
#include <BLEServer.h>
#include <BLEUtils.h>
#include <BLE2902.h>

#define KUTU_NO 1

const int BUTON_PIN = 4;   // D4: mikro anahtar (anahtarın diğer ucu GND)
const int BOOT_PIN  = 0;   // karttaki BOOT düğmesi: test için buton yerine geçer
const int LED_PIN   = 25;  // D25: 1k direnç -> 2N2222 -> buton LED'i
const int KART_LED  = 2;   // karttaki küçük mavi LED: aynı ışığı gösterir

#define NUS_SERVICE "6e400001-b5a3-f393-e0a9-e50e24dcca9e"
#define NUS_RX      "6e400002-b5a3-f393-e0a9-e50e24dcca9e"
#define NUS_TX      "6e400003-b5a3-f393-e0a9-e50e24dcca9e"

enum Mod { OFF, BREATHE, SOLID, BLINK, URGENT, WIN, WRONG, ARIYOR };
volatile Mod mod = ARIYOR;
volatile unsigned long modBasi = 0;
BLECharacteristic *txChar;
volatile bool bagli = false;
bool oncekiBagli = false;

void modAyarla(Mod m) { mod = m; modBasi = millis(); }

class SunucuOlaylari : public BLEServerCallbacks {
  void onConnect(BLEServer *s) { bagli = true; }
  void onDisconnect(BLEServer *s) { bagli = false; }
};

class GelenKomut : public BLECharacteristicCallbacks {
  void onWrite(BLECharacteristic *c) {
    String v = String(c->getValue().c_str());
    v.trim();
    v.toUpperCase();
    Serial.println("Komut: " + v);
    if (v.startsWith("OFF"))          modAyarla(OFF);
    else if (v.startsWith("BREATHE")) modAyarla(BREATHE);
    else if (v.startsWith("SOLID"))   modAyarla(SOLID);
    else if (v.startsWith("BLINK"))   modAyarla(BLINK);
    else if (v.startsWith("URGENT"))  modAyarla(URGENT);
    else if (v.startsWith("WIN"))     modAyarla(WIN);
    else if (v.startsWith("WRONG"))   modAyarla(WRONG);
  }
};

void parlaklik(int d) {  // 0-255
#if ESP_ARDUINO_VERSION_MAJOR >= 3
  ledcWrite(LED_PIN, d);
  ledcWrite(KART_LED, d);
#else
  ledcWrite(0, d);
  ledcWrite(1, d);
#endif
}

int isikHesapla() {
  unsigned long t = millis() - modBasi;
  switch (mod) {
    case OFF:     return 0;
    case SOLID:   return 255;
    case BREATHE: { float x = (1 - cos(t * 2 * PI / 3000.0)) / 2; return 15 + (int)(x * 160); }
    case BLINK:   return (t / 150) % 2 ? 0 : 255;
    case URGENT:  return (t / 300) % 2 ? 0 : 255;
    case WIN:     return (t / 80) % 2 ? 40 : 255;
    case WRONG:   return (t < 1600 && (t / 400) % 2 == 0) ? 255 : 0;
    case ARIYOR:  return (t % 2000) < 120 ? 180 : 0;  // bağlantı bekliyor: kısa parlama
  }
  return 0;
}

void setup() {
  Serial.begin(115200);
  pinMode(BUTON_PIN, INPUT_PULLUP);
  pinMode(BOOT_PIN, INPUT_PULLUP);
#if ESP_ARDUINO_VERSION_MAJOR >= 3
  ledcAttach(LED_PIN, 5000, 8);
  ledcAttach(KART_LED, 5000, 8);
#else
  ledcSetup(0, 5000, 8); ledcAttachPin(LED_PIN, 0);
  ledcSetup(1, 5000, 8); ledcAttachPin(KART_LED, 1);
#endif

  String ad = "Buzzer-" + String(KUTU_NO);
  BLEDevice::init(ad.c_str());
  BLEServer *srv = BLEDevice::createServer();
  srv->setCallbacks(new SunucuOlaylari());
  BLEService *svc = srv->createService(NUS_SERVICE);
  txChar = svc->createCharacteristic(NUS_TX, BLECharacteristic::PROPERTY_NOTIFY);
  txChar->addDescriptor(new BLE2902());
  BLECharacteristic *rx = svc->createCharacteristic(NUS_RX,
      BLECharacteristic::PROPERTY_WRITE | BLECharacteristic::PROPERTY_WRITE_NR);
  rx->setCallbacks(new GelenKomut());
  svc->start();
  BLEDevice::getAdvertising()->setScanResponse(true);
  BLEDevice::startAdvertising();
  modAyarla(ARIYOR);
  Serial.println(ad + " hazir, baglanti bekleniyor");
}

void loop() {
  // bağlantı durumu
  if (bagli && !oncekiBagli) { modAyarla(OFF); Serial.println("Baglandi"); }
  if (!bagli && oncekiBagli) {
    delay(300);
    BLEDevice::startAdvertising();
    modAyarla(ARIYOR);
    Serial.println("Baglanti koptu, yeniden bekleniyor");
  }
  oncekiBagli = bagli;

  // buton: ilk temas sayılır, 30 ms içindeki titreşimler yok sayılır
  static bool sonDurum = false;
  static unsigned long sonDegisim = 0, sonGonderim = 0;
  bool basili = digitalRead(BUTON_PIN) == LOW || digitalRead(BOOT_PIN) == LOW;
  if (basili != sonDurum && millis() - sonDegisim > 30) {
    sonDegisim = millis();
    sonDurum = basili;
    if (basili && millis() - sonGonderim > 200) {
      sonGonderim = millis();
      if (bagli) { txChar->setValue("P"); txChar->notify(); }
      Serial.println("BASILDI");
    }
  }

  parlaklik(isikHesapla());
  delay(5);
}
