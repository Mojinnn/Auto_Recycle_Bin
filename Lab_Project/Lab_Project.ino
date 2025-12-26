#include <LiquidCrystal_I2C.h>
#include <Wire.h>
#include <ESP32Servo.h>
#include <Ticker.h>
#include <WiFi.h>
#include <WebServer.h>

/*======================== GLOBAL VARIABLES ========================*/
LiquidCrystal_I2C lcd(0x27, 16, 2);
Servo myservo;
/* Timer with Ticker */
Ticker percentTicker;
WebServer server(80);

volatile bool percentFlag = false;
volatile bool gasDetected = false;
bool full = false;

/*--------Dectect Turn on--------*/
long duration = 0;
float distance = 0.0;
/*--------Get percentage--------*/
long duration_percent = 0;
float percent = 0.0;


int gas_value = 0;
float ppm = 0.0;
int gas_digi  = 0;

/*======================== Wi-Fi CONFIG & CONNECT ========================*/
const char* ssid = "LV";
const char* password = "16112004";

void connectWiFi() {
  WiFi.begin(ssid, password);
  Serial.print("Connecting to WiFi...");
  while (WiFi.status() != WL_CONNECTED) {
    delay(500);
    Serial.print(".");
  }
  Serial.println("\nConnected!");
  Serial.print("IP Address: ");
  Serial.println(WiFi.localIP());
}

/*======================== PIN CONFIG ========================*/
#define SDA             4
#define SCL             5
#define SERVO_PIN       0
#define LED             3
#define GASPIN          1
#define GAS_Digi        7
#define BUZZER          2
/*--------Dectect Turn on--------*/
#define trigPin         20
#define echoPin         10
/*--------Get percentage--------*/
#define trigPin_percent 18
#define echoPin_percent 19


/*======================== ISR ========================*/
/* --- ISR Timer --- */
void percentISR() {
  percentFlag = true; 
}   

/* ----ISR mq2_buzzer ---- */
void IRAM_ATTR mq2_buzzer_ISR () {
  gasDetected = true;
}

/*======================== OTHERS FUNCTION ========================*/
void getDistance() {
  digitalWrite(trigPin, LOW);
  delayMicroseconds(2);
  digitalWrite(trigPin, HIGH);
  delayMicroseconds(10);
  digitalWrite(trigPin, LOW);

  duration = pulseIn(echoPin, HIGH);
  if (duration == 0) {
    distance = -1;
  }
  else {
    distance = duration * 0.034 / 2;
  }
}

void getPercentFull() {
  digitalWrite(trigPin_percent, LOW);
  delayMicroseconds(2);
  digitalWrite(trigPin_percent, HIGH);
  delayMicroseconds(10);
  digitalWrite(trigPin_percent, LOW);

  duration_percent = pulseIn(echoPin_percent, HIGH);
  if (duration_percent == 0) {
    percent = -1;
  }
  else {
    percent = ((21 - (duration_percent * 0.034 / 2)) / 13) * 100;
    if (percent < 0) {
      percent = 0;
    } else if (percent > 100) {
      percent = 100;
    }
  }
}

float mapGas(float x, float in_min, float in_max, float out_min, float out_max) {
  return ((x - in_min)  / ((in_max - in_min) + out_min)) * (out_max - out_min);
}


/*======================== HTML PAGES ========================*/
const char MAIN_page[] PROGMEM = R"=====( 
<!DOCTYPE html>
<html lang="vi">
<head>
  <meta charset="UTF-8" />
  <meta name="viewport" content="width=device-width, initial-scale=1.0" />
  <title>Auto Bin Dashboard</title>
  <style>
    body {
      font-family: 'Segoe UI', sans-serif;
      background-color: #f6f8fb;
      text-align: center;
      margin: 0;
      padding: 30px;
    }

    h1 {
      font-size: 28px;
      margin-bottom: 30px;
    }

    .dashboard {
      display: flex;
      flex-direction: column;
      align-items: center;
      gap: 30px;
    }

    /* Top row: Percent */
    .top-row {
      display: flex;
      justify-content: center;
      width: 100%;
    }

    /* Bottom row */
    .bottom-row {
      display: flex;
      justify-content: center;
      gap: 20px;
      flex-wrap: wrap;
    }

    .card {
      background: white;
      border-radius: 15px;
      box-shadow: 0 3px 8px rgba(0, 0, 0, 0.15);
      padding: 20px;
      min-width: 200px;
    }

    /* Percent card */
    .big-card {
      width: 300px;
      height: 300px;
      font-size: 22px;
    }

    /* Small card below */
    .small-card {
      width: 220px;
      font-size: 18px;
    }

    .value {
      font-size: 28px;
      color: darkblue;
      margin-top: 10px;
    }

    .circle {
      position: relative;
      width: 180px;
      height: 180px;
      border-radius: 50%;
      background: conic-gradient(#4fc3f7 calc(var(--percent) * 1%), #ffffff 0);
      display: flex;
      align-items: center;
      justify-content: center;
      margin: 20px auto;
      font-size: 36px;
      font-weight: bold;
      color: #333;
      box-shadow: inset 0 0 10px rgba(0,0,0,0.1);
    }
    .circle span {
      position: absolute;
    }

    /* Card blink when detect gas */
    @keyframes blink {
      0% { background-color: #fff; color: #d32f2f; }
      50% { background-color: #d32f2f; color: #fff; }
      100% { background-color: #fff; color: #d32f2f; }
    }

    .alert {
      animation: blink 1s infinite;
      border: 2px solid #d32f2f;
    }
  </style>
</head>
<body>
  <h1>Auto Bin Dashboard</h1>

  <div class="dashboard">
    <!-- Top row -->
    <div class="top-row">
      <div class="card big-card">
        <div>📊 Lượng rác</div>
        <div class="circle" id="trash_percent">0%</div>
      </div>
    </div>

    <!-- Bottom row -->
    <div class="bottom-row">
      <div class="card small-card">
        <div>💨 Nồng độ khí Gas (ppm)</div>
        <div class="value" id="gas_ppm">0 ppm</div>
      </div>

      <div class="card small-card">
        <div>🚨 Cảnh báo khí Gas</div>
        <div class="value" id="lid_status">An toàn</div>
      </div>
    </div>
  </div>

  <script>
    async function updateData() {
      try {
        const response = await fetch("/status");
        const data = await response.json();

        // Cập nhật giá trị
        document.getElementById("gas_ppm").innerText = `${data.ppm.toFixed(1)} ppm`;
        document.getElementById("lid_status").innerText = data.lid;

        // Cập nhật vòng tròn phần trăm
        const percent = Math.round(data.percent);
        const circle = document.getElementById('trash_percent');
        circle.style.setProperty('--percent', percent);
        circle.innerText = percent + "%";

        // Kiểm tra trạng thái khí gas để nhấp nháy
        const alertCard = document.getElementById("lid_status").parentElement;
        if (data.lid.toLowerCase().includes("nguy")) {
          alertCard.classList.add("alert");
        } else {
          alertCard.classList.remove("alert");
        }

      } catch (error) {
        console.error("Fetch error:", error);
      }
    }

    setInterval(updateData, 2000);
    updateData();
</script>
</body>
</html>
)=====";


/*======================== WEB SERVER HANDLER ========================*/
void handleRoot() {
  server.send_P(200, "text/html", MAIN_page);
}

void handleStatus() {
  String lidStatus;

  if (gasDetected) lidStatus = "Nguy Hiểm!";
  else lidStatus = "An Toàn";

  String json = "{";
  json += "\"ppm\":" + String(ppm, 1) + ",";
  json += "\"percent\":" + String(percent, 1) + ",";
  json += "\"lid\":\"" + lidStatus + "\"";
  json += "}";
  server.send(200, "application/json", json);
}


/*======================== SETUP FUNCTION ========================*/
void setup() {
  // put your setup code here, to run once:
  pinMode(trigPin, OUTPUT);
  pinMode(echoPin, INPUT);

  pinMode(LED, OUTPUT);

  pinMode(GASPIN, INPUT);
  pinMode(GAS_Digi, INPUT);

  pinMode(BUZZER, OUTPUT);

  pinMode(trigPin_percent, OUTPUT);
  pinMode(echoPin_percent, INPUT);

  digitalWrite(BUZZER, LOW);

  Serial.begin(9600);

  Wire.begin(SDA, SCL);

  lcd.begin();
  lcd.backlight();
  lcd.setCursor(0, 0);
  lcd.print("ESP32-C3 Ready!");
  lcd.clear();

  myservo.attach(SERVO_PIN);
  myservo.write(0);

  // timer config
  percentTicker.attach(2, percentISR);
  attachInterrupt(GAS_Digi, mq2_buzzer_ISR, FALLING);

  connectWiFi();
  server.on("/", handleRoot);
  server.on("/status", handleStatus);
  server.begin();
  Serial.println("Web server start");
}


/*======================== LOOP FUNCTION ========================*/
void loop() {
  // put your main code here, to run repeatedly:
  server.handleClient();

  getDistance();
  getPercentFull();

  Serial.print("Distance: ");
  Serial.println(distance);


  gas_value = analogRead(GASPIN);
  ppm = mapGas(gas_value, 0, 4095, 0, 10000);  
  Serial.println(gas_value);
  Serial.print("Gas (ppm): ");
  Serial.println(ppm);

  gas_digi  = digitalRead(GAS_Digi);

  Serial.print("Khi Gas Digital: ");
  Serial.println(gas_digi);

  if (gasDetected) {
    tone(BUZZER, 1000);
    Serial.println("Coi keu");
    if (gas_digi == HIGH) {
      gasDetected = false;
      Serial.println("Coi tat");
      noTone(BUZZER);
    }
  }


  if (!full) {
    if (distance > 0 && distance < 20) {
      myservo.write(90);
      lcd.setCursor(0, 0);
      lcd.print("Thung rac da mo!");
      delay(2000);
      myservo.write(0);
    } else {
      myservo.write(0);
      lcd.setCursor(0, 0);
      lcd.print("Thung rac dong!");
    }
  }

  if (percentFlag) {
    percentFlag = false;  // reset flag
    getPercentFull();

    Serial.print("Percent: ");
    Serial.println(percent);                                                                                                                        

    lcd.setCursor(0, 1);
    lcd.print("Khi Gas:     ");
    lcd.setCursor(8, 1);
    lcd.print(ppm, 0);
    lcd.print("ppm        ");

    if (percent >= 90) {
      lcd.setCursor(0, 0);
      lcd.print("Rac sap day roi !!!");
      digitalWrite(LED, HIGH);
      full = true;
    }
    else {
      digitalWrite(LED, LOW);
      full = false;
    }
  }

  delay(200);
}