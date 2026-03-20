#include <WiFi.h>
#include <WebServer.h>
#include <DHT.h>

// WiFi Credentials
#define WIFI_SSID "Wokwi-GUEST"
#define WIFI_PASSWORD ""
#define WIFI_CHANNEL 6

// Sensor Pins
#define DHTPIN 15
#define DHTTYPE DHT22
#define POT_PIN 34 

DHT dht(DHTPIN, DHTTYPE);
WebServer server(80);

// --- DASHBOARD ---
const char INDEX_HTML[] = R"=====(
<!DOCTYPE html>
<html>
<head>
  <title>Patient Health Monitor</title>
  <meta name="viewport" content="width=device-width, initial-scale=1">

  <style>
    body {
      font-family: 'Segoe UI', sans-serif;
      text-align: center;
      background: linear-gradient(135deg, #1a73e8, #6dd5fa);
      margin:0; padding:20px; transition: 0.5s; color: #fff;
    }
    
    /* Overlay to unlock audio */
    #overlay {
      position: fixed; top: 0; left: 0; width: 100%; height: 100%;
      background: rgba(0,0,0,0.85); display: flex; flex-direction: column;
      justify-content: center; align-items: center; z-index: 1000;
    }
    #startBtn {
      padding: 20px 40px; font-size: 24px; cursor: pointer;
      border-radius: 50px; border: none; background: #00ffcc; color: #121212;
      font-weight: bold; box-shadow: 0 0 20px #00ffcc;
    }

    .container { display: flex; justify-content: center; flex-wrap: wrap; gap: 20px; margin-top: 20px; }
    .card {
      background: rgba(255,255,255,0.15); backdrop-filter: blur(10px);
      padding: 25px; width: 220px; border-radius: 20px;
      box-shadow: 0 10px 25px rgba(0,0,0,0.2); transition: 0.3s;
    }
    .value { font-size: 48px; font-weight: bold; margin: 10px 0; }
    .progress { height: 8px; background: rgba(255,255,255,0.2); border-radius: 10px; overflow: hidden; margin-top:10px;}
    .bar { height: 100%; width: 0%; background: #00ffcc; transition: width 0.5s; }
    
    .pulse { animation: pulse 0.5s ease-in-out; }
    @keyframes pulse { 50% { transform: scale(1.1); color: #ff0000; } }

    #status { margin-top: 30px; padding: 15px; border-radius: 10px; font-weight: bold; display: inline-block; width: 80%; }
    .stable { background: #00c853; }
    .critical { background: #d50000; animation: shake 0.5s infinite; }

    @keyframes shake {
      0%, 100% { transform: translateX(0); }
      25% { transform: translateX(-5px); }
      75% { transform: translateX(5px); }
    }
  </style>
</head>

<body>

  <!-- 1. The Startup Overlay -->
  <div id="overlay">
    <h2>Healthcare System Ready</h2>
    <p>Browser requires a click to enable audio alarms.</p>
    <button id="startBtn" onclick="initMonitor()">START MONITORING</button>
  </div>

  <h1>Live Health Monitor</h1>

  <div class="container">
    <div class="card">
      <div class="label">Temperature</div>
      <div class="value" id="temp">--</div><div>°C</div>
      <div class="progress"><div id="tempBar" class="bar"></div></div>
    </div>

    <div class="card">
      <div class="label">Heart Rate</div>
      <div class="value" id="bpm">--</div><div>BPM</div>
      <div class="progress"><div id="bpmBar" class="bar"></div></div>
    </div>
  </div>

  <div id="status" class="stable">Waiting for Data...</div>

  <script>
  let isMonitoring = false;
  let alarmPlaying = false;
  
  // Use a reliable alarm sound link
  const alarm = new Audio("https://actions.google.com/sounds/v1/alarms/alarm_clock.ogg");
  alarm.loop = true;

  // 2. Click handler to unlock audio
  function initMonitor() {
    document.getElementById('overlay').style.display = 'none';
    isMonitoring = true;
    
    // Play and immediately pause to "prime" the audio for later
    alarm.play().then(() => {
      alarm.pause();
      alarm.currentTime = 0;
    }).catch(e => console.log("Audio Init error:", e));
    
    update();
    setInterval(update, 1500);
  }

  function playAlarm() {
    if (!alarmPlaying) {
      alarm.play().catch(e => console.error("Play failed:", e));
      alarmPlaying = true;
    }
  }

  function stopAlarm() {
    if (alarmPlaying) {
      alarm.pause();
      alarm.currentTime = 0;
      alarmPlaying = false;
    }
  }

  function update() {
    if(!isMonitoring) return;

    fetch('/data')
    .then(r => r.json())
    .then(data => {
      let temp = parseFloat(data.temp);
      let bpm = parseInt(data.bpm);

      document.getElementById('temp').innerText = temp.toFixed(1);
      document.getElementById('bpm').innerText = bpm;

      // Progress bars (normalized for visibility)
      // Temp: maps 30-42 range | BPM: maps 40-160 range
      let tempPercent = Math.max(0, Math.min(100, ((temp - 30) / 12) * 100));
      let bpmPercent = Math.max(0, Math.min(100, ((bpm - 40) / 120) * 100));
      
      document.getElementById('tempBar').style.width = tempPercent + "%";
      document.getElementById('bpmBar').style.width = bpmPercent + "%";

      // Heartbeat pulse if BPM is high
      if(bpm > 100) {
        document.getElementById('bpm').classList.add('pulse');
        setTimeout(() => document.getElementById('bpm').classList.remove('pulse'), 500);
      }

      // EMERGENCY LOGIC
      let critical = (temp > 38.0 || bpm > 100 || bpm < 60);
      let status = document.getElementById('status');

      if (critical) {
        document.body.style.background = "#b71c1c";
        status.innerText = "EMERGENCY: CRITICAL Vitals";
        status.className = "critical";
        playAlarm();
      } else {
        document.body.style.background = "linear-gradient(135deg, #1a73e8, #6dd5fa)";
        status.innerText = "Patient Stable";
        status.className = "stable";
        stopAlarm();
      }
    })
    .catch(e => {
      console.log("Connection lost");
      stopAlarm();
    });
  }
</script>

</body>
</html>
)=====";

void handleData() {
  // 1. Read Temperature
  float t = dht.readTemperature();
  
  // 2. Accurate Heart Rate Reading
  // We take 10 readings and average them to remove "flicker"
  long sum = 0;
  for(int i=0; i<10; i++) {
    sum += analogRead(POT_PIN);
    delay(1);
  }
  int avgPot = sum / 10;
  
  // Map 0-4095 to a realistic human range (45 to 165 BPM)
  int bpm = map(avgPot, 0, 4095, 45, 165);

  // Debugging (Check your Serial Monitor!)
  Serial.print("Raw Pot: "); Serial.print(avgPot);
  Serial.print(" | BPM: "); Serial.print(bpm);
  Serial.print(" | Temp: "); Serial.println(t);

  if (isnan(t)) t = 0.0;

  String json = "{\"temp\":" + String(t) + ",\"bpm\":" + String(bpm) + "}";
  server.send(200, "application/json", json);
}

void setup() {
  Serial.begin(115200);
  dht.begin();
  
  // Configure ADC for higher accuracy
  analogReadResolution(12); // ESP32 uses 0-4095

  WiFi.begin(WIFI_SSID, WIFI_PASSWORD, WIFI_CHANNEL);
  while (WiFi.status() != WL_CONNECTED) { delay(500); Serial.print("."); }
  
  Serial.println("\nWiFi Connected. Server active at http://localhost:8180");

  server.on("/", []() { server.send(200, "text/html", INDEX_HTML); });
  server.on("/data", handleData);
  server.begin();
}

void loop() {
  server.handleClient();
  delay(2);
}