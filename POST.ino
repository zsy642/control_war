#include <Wire.h>

void setup() {
  Wire.begin();
  Serial.begin(115200);
  while (!Serial); // 等待串口连接
  Serial.println("\n--- I2C Scanner Started  ---");
}

void loop() {
  byte error, address;
  int nDevices = 0;

  Serial.println("Scanning I2C bus...");

  for (address = 1; address < 127; address++ ) {
    // I2C 扫描的核心逻辑
    Wire.beginTransmission(address);
    error = Wire.endTransmission();

    if (error == 0) {
      Serial.print("✅ I2C device discovered, address is: 0x");
      if (address < 16) Serial.print("0");
      Serial.print(address, HEX);
      Serial.println("  (!Please remember this address!)");
      nDevices++;
    }
    else if (error == 4) {
      Serial.print("❌ at address 0x");
      if (address < 16) Serial.print("0");
      Serial.println(address, HEX);
      Serial.println(" Unknown error found");
    }
  }
  
  if (nDevices == 0) {
    Serial.println("⚠️ No I2C device found. Please check if SDA/SCL are reversed!");
  } else {
    Serial.println("Scan completed。\n");
  }

  delay(5000); // 每 5 秒扫描一次
}
