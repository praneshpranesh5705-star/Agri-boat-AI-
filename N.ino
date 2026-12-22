#include <WiFi.h>
#include <WebServer.h>

// =====================================
// WIFI SETTINGS
// =====================================
//const char* WIFI_SSID  = "Skylink Wifi  Yadhronics_2.4G";
//const char* WIFI_PASS  = "Yadh#2902";


const char* WIFI_SSID  = "RVSMCT";
const char* WIFI_PASS  = "";
// Fallback access point
const char* AP_SSID = "YADHRONICS-ROBOT";
const char* AP_PASS = "ChangeThis123";

// =====================================
// LEFT L298N PINS
// =====================================
#define LEFT_IN1  26
#define LEFT_IN2  27
#define LEFT_EN   25

// =====================================
// RIGHT L298N PINS
// =====================================
#define RIGHT_IN1 33
#define RIGHT_IN2 32
#define RIGHT_EN  14

// PWM configuration (Arduino ESP32 Core 3.x)
#define PWM_FREQ  1000
#define PWM_RES   8

WebServer server(80);

int motorSpeed = 180;
String currentMove = "STOP";
unsigned long lastCommandTime = 0;

const unsigned long COMMAND_TIMEOUT = 700;

// =====================================
// WEB APPLICATION
// =====================================
const char webpage[] PROGMEM = R"rawliteral(
<!DOCTYPE html>
<html>
<head>
<meta name="viewport" content="width=device-width, initial-scale=1">
<title>Yadhronics Robot Car</title>

<style>
* { box-sizing: border-box; }

body {
  margin: 0;
  font-family: Arial, sans-serif;
  background: #101827;
  color: white;
  text-align: center;
}

.container {
  max-width: 430px;
  margin: auto;
  padding: 22px;
}

h2 { color: #38bdf8; }

.status {
  padding: 12px;
  background: #1e293b;
  border-radius: 10px;
  margin: 15px 0;
}

.controls {
  display: grid;
  grid-template-columns: repeat(3, 1fr);
  gap: 12px;
  margin: 25px auto;
}

button {
  border: 0;
  border-radius: 15px;
  min-height: 75px;
  font-size: 27px;
  font-weight: bold;
  color: white;
  background: #2563eb;
  touch-action: none;
  user-select: none;
  -webkit-user-select: none;
}

button:active { background: #0ea5e9; }

.forward { grid-column: 2; }
.left { grid-column: 1; grid-row: 2; }
.stop { grid-column: 2; grid-row: 2; background: #dc2626; }
.right { grid-column: 3; grid-row: 2; }
.reverse { grid-column: 2; grid-row: 3; }

.speed-box {
  background: #1e293b;
  padding: 18px;
  border-radius: 12px;
}

input { width: 100%; }

.small {
  font-size: 13px;
  color: #94a3b8;
}
</style>
</head>

<body>
<div class="container">

<h2>YADHRONICS ROBOT CAR</h2>
<p class="small">ESP32 Wi-Fi Remote Controller</p>

<div class="status">
  Status: <strong id="status">Connecting...</strong><br>
  Direction: <strong id="direction">STOP</strong>
</div>

<div class="controls">
  <button class="forward" data-move="F">▲</button>
  <button class="left" data-move="L">◀</button>
  <button class="stop" id="stop">■</button>
  <button class="right" data-move="R">▶</button>
  <button class="reverse" data-move="B">▼</button>
</div>

<div class="speed-box">
  <h3>Motor Speed: <span id="speedValue">180</span></h3>
  <input type="range" min="0" max="255"
         value="180" id="speed">
  <p class="small">0 = Stop | 255 = Maximum</p>
</div>

<p class="small">
  Hold a direction button to move. Release to stop.
</p>
</div>

<script>
let selectedMove = "STOP";
let speed = 180;
let held = false;
let timer = null;
let pending = Promise.resolve();

const statusText = document.getElementById("status");
const directionText = document.getElementById("direction");

function send(move) {
  selectedMove = move;
  directionText.textContent = move;
  pending = pending.then(async () => {
    try {
      const response = await fetch(
        `/cmd?move=${move}&speed=${speed}`,
        { cache: "no-store" }
      );
      if (!response.ok) throw new Error("Request failed");
      statusText.textContent = "Connected";
    } catch (e) {
      statusText.textContent = "Connection error";
    }
  });
}

function startMove(move) {
  held = true;
  clearInterval(timer);
  send(move);

  // Keep the command alive while button is held.
  timer = setInterval(() => {
    if (held) send(move);
  }, 250);
}

function stopMove() {
  held = false;
  clearInterval(timer);
  send("STOP");
}

document.querySelectorAll("[data-move]").forEach(button => {
  const move = button.dataset.move;

  button.addEventListener("pointerdown", e => {
    e.preventDefault();
    button.setPointerCapture(e.pointerId);
    startMove(move);
  });

  button.addEventListener("pointerup", stopMove);
  button.addEventListener("pointercancel", stopMove);
  button.addEventListener("lostpointercapture", stopMove);
});

document.getElementById("stop").addEventListener("click", stopMove);

document.getElementById("speed").addEventListener("input", e => {
  speed = Number(e.target.value);
  document.getElementById("speedValue").textContent = speed;
  if (held) send(selectedMove);
});

// Keyboard support
const keys = {
  ArrowUp: "F",
  ArrowDown: "B",
  ArrowLeft: "L",
  ArrowRight: "R"
};

document.addEventListener("keydown", e => {
  if (keys[e.key] && !e.repeat) {
    e.preventDefault();
    startMove(keys[e.key]);
  }
  if (e.key === " ") stopMove();
});

document.addEventListener("keyup", e => {
  if (keys[e.key]) stopMove();
});

window.addEventListener("blur", stopMove);
document.addEventListener("visibilitychange", () => {
  if (document.hidden) stopMove();
});

window.addEventListener("load", () => send("STOP"));
</script>
</body>
</html>
)rawliteral";

// =====================================
// MOTOR CONTROL
// =====================================
void setLeft(int direction, int speedValue) {
  if (direction > 0) {
    digitalWrite(LEFT_IN1, HIGH);
    digitalWrite(LEFT_IN2, LOW);
  } else if (direction < 0) {
    digitalWrite(LEFT_IN1, LOW);
    digitalWrite(LEFT_IN2, HIGH);
  } else {
    digitalWrite(LEFT_IN1, LOW);
    digitalWrite(LEFT_IN2, LOW);
  }

  ledcWrite(LEFT_EN, direction == 0 ? 0 : speedValue);
}

void setRight(int direction, int speedValue) {
  if (direction > 0) {
    digitalWrite(RIGHT_IN1, HIGH);
    digitalWrite(RIGHT_IN2, LOW);
  } else if (direction < 0) {
    digitalWrite(RIGHT_IN1, LOW);
    digitalWrite(RIGHT_IN2, HIGH);
  } else {
    digitalWrite(RIGHT_IN1, LOW);
    digitalWrite(RIGHT_IN2, LOW);
  }

  ledcWrite(RIGHT_EN, direction == 0 ? 0 : speedValue);
}

void stopCar() {
  setLeft(0, 0);
  setRight(0, 0);
  currentMove = "STOP";
}

void moveCar(String move) {
  if (move == "F") {
    setLeft(1, motorSpeed);
    setRight(1, motorSpeed);
  }
  else if (move == "B") {
    setLeft(-1, motorSpeed);
    setRight(-1, motorSpeed);
  }
  else if (move == "L") {
    setLeft(-1, motorSpeed);
    setRight(1, motorSpeed);
  }
  else if (move == "R") {
    setLeft(1, motorSpeed);
    setRight(-1, motorSpeed);
  }
  else {
    stopCar();
    return;
  }

  currentMove = move;
}

// =====================================
// WEB SERVER HANDLERS
// =====================================
void handleRoot() {
  server.send_P(200, "text/html", webpage);
}

void handleCommand() {
  String move = server.arg("move");

  if (server.hasArg("speed")) {
    motorSpeed = constrain(server.arg("speed").toInt(), 0, 255);
  }

  moveCar(move);
  lastCommandTime = millis();

  server.send(200, "text/plain", "OK");
}

void handleStatus() {
  String json = "{\"move\":\"" + currentMove +
                "\",\"speed\":" + String(motorSpeed) + "}";
  server.send(200, "application/json", json);
}

// =====================================
// SETUP
// =====================================
void setup() {
  Serial.begin(115200);

  pinMode(LEFT_IN1, OUTPUT);
  pinMode(LEFT_IN2, OUTPUT);
  pinMode(RIGHT_IN1, OUTPUT);
  pinMode(RIGHT_IN2, OUTPUT);

  ledcAttach(LEFT_EN, PWM_FREQ, PWM_RES);
  ledcAttach(RIGHT_EN, PWM_FREQ, PWM_RES);

  stopCar();

  WiFi.mode(WIFI_STA);
  WiFi.begin(WIFI_SSID, WIFI_PASS);

  Serial.print("Connecting to Wi-Fi");

  unsigned long start = millis();

  while (WiFi.status() != WL_CONNECTED &&
         millis() - start < 15000) {
    delay(500);
    Serial.print(".");
  }

  if (WiFi.status() == WL_CONNECTED) {
    Serial.println("\nWi-Fi connected!");
    Serial.print("Robot IP: ");
    Serial.println(WiFi.localIP());
  } else {
    Serial.println("\nStarting robot access point...");
    WiFi.mode(WIFI_AP);
    WiFi.softAP(AP_SSID, AP_PASS);

    Serial.print("Access Point IP: ");
    Serial.println(WiFi.softAPIP());
  }

  server.on("/", HTTP_GET, handleRoot);
  server.on("/cmd", HTTP_GET, handleCommand);
  server.on("/status", HTTP_GET, handleStatus);

  server.begin();

  lastCommandTime = millis();

  Serial.println("Robot web server started!");
}

// =====================================
// MAIN LOOP
// =====================================
void loop() {
  server.handleClient();

  // Stop automatically if commands stop arriving.
  if (currentMove != "STOP" &&
      millis() - lastCommandTime > COMMAND_TIMEOUT) {
    stopCar();
  }
}
