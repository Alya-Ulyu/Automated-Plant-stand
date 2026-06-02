/*
   ESP8266 NodeMCU + OLED Display
   ПОДДЕРЖКА РУССКОГО ЯЗЫКА через библиотеку U8g2
   Управление с телефона через WiFi
*/

#include <ESP8266WiFi.h>
#include <ESPAsyncWebServer.h>
#include <U8g2lib.h>

#define LED_PIN 13            // D7
#define PIN_SENSOR_LIQUID 12  // D6

// Настройки WiFi точки доступа
const char *ssid = "ESP8266_Display";
const char *password = "12345678";

// Инициализация дисплея (I2C, адрес 0x3C)
// U8G2_R0 - без поворота, U8G2_R1/R2/R3 для поворота
U8G2_SSD1306_128X64_NONAME_F_HW_I2C u8g2(U8G2_R0, /* reset=*/U8X8_PIN_NONE);

// Создаём веб-сервер
AsyncWebServer server(80);

// Переменная для хранения текста (теперь может содержать русские буквы)
String displayText = "Привет!";

// Переменная для хранения состояния датчика жидкости
bool liquidSensorState = false;
unsigned long lastSensorRead = 0;
const unsigned long sensorReadInterval = 500;  // Читаем датчик раз в 500мс

// ========== HTML страница (та же, что и раньше) ==========
const char index_html[] PROGMEM = R"rawliteral(
<!DOCTYPE html>
<html>
<head>
    <meta name="viewport" content="width=device-width, initial-scale=1">
    <meta charset="UTF-8">
    <title>ESP8266 OLED Control</title>
    <style>
        body {
            font-family: Arial, sans-serif;
            text-align: center;
            margin-top: 50px;
            background: linear-gradient(135deg, #667eea 0%, #764ba2 100%);
            color: white;
            min-height: 100vh;
        }
        .container {
            max-width: 500px;
            margin: 0 auto;
            padding: 20px;
        }
        h1 {
            font-size: 2em;
            margin-bottom: 30px;
        }
        .display-preview {
            background: #000;
            border-radius: 15px;
            padding: 20px;
            margin-bottom: 30px;
            border: 3px solid #fff;
            min-height: 120px;
            word-wrap: break-word;
        }
        .display-preview h3 {
            margin: 0 0 10px 0;
            color: #888;
        }
        .display-preview p {
            font-size: 1.2em;
            margin: 0;
            color: #0f0;
            font-family: monospace;
        }
        input {
            width: 90%;
            padding: 15px;
            font-size: 16px;
            margin: 10px 0;
            border: none;
            border-radius: 25px;
            text-align: center;
        }
        button {
            background: #4CAF50;
            color: white;
            padding: 12px 30px;
            font-size: 16px;
            border: none;
            border-radius: 25px;
            cursor: pointer;
            margin: 5px;
            transition: transform 0.2s;
        }
        button:hover {
            transform: scale(1.05);
        }
        button.clear {
            background: #f44336;
        }
        .status {
            margin-top: 20px;
            padding: 10px;
            background: rgba(255,255,255,0.2);
            border-radius: 10px;
            font-size: 14px;
        }
        .preset-buttons {
            margin-top: 20px;
        }
        .preset-buttons button {
            background: #2196F3;
            padding: 8px 15px;
            font-size: 14px;
        }
        .led-control {
            margin-top: 20px;
            padding-top: 20px;
            border-top: 1px solid rgba(255,255,255,0.3);
        }
        .led-status {
            display: inline-block;
            width: 20px;
            height: 20px;
            border-radius: 50%;
            margin-left: 10px;
            vertical-align: middle;
        }
        .led-status.on {
            background-color: #4CAF50;
            box-shadow: 0 0 10px #4CAF50;
        }
        .led-status.off {
            background-color: #666;
        }
                .sensor-status {
            margin-top: 20px;
            padding: 15px;
            background: rgba(0,0,0,0.5);
            border-radius: 15px;
        }
        .sensor-status h3 {
            margin: 0 0 10px 0;
        }
        .sensor-value {
            font-size: 1.5em;
            font-weight: bold;
            padding: 10px;
            border-radius: 10px;
            display: inline-block;
        }
        .sensor-value.ok {
            background: #4CAF50;
            color: white;
        }
        .sensor-value.warning {
            background: #f44336;
            color: white;
        }
        @media (max-width: 480px) {
            h1 { font-size: 1.5em; }
            button { padding: 10px 20px; }
        }
    </style>
</head>
<body>
    <div class="container">
        <h1>📟 OLED Дисплей</h1>
        
        <div class="display-preview">
            <h3>Текст на дисплее:</h3>
            <p id="currentText">Загрузка...</p>
        </div>

        <div class="sensor-status">
            <h3>💧 Датчик жидкости</h3>
            <div id="sensorStatus" class="sensor-value">---</div>
            <div style="margin-top: 5px; font-size: 12px;">Пин D6 (GPIO12)</div>
        </div>
        
        <input type="text" id="messageInput" placeholder="Введите текст (можно по-русски)..." maxlength="64">
        
        <div>
            <button onclick="sendMessage()">📤 Отправить</button>
            <button onclick="clearDisplay()" class="clear">🗑 Очистить</button>
        </div>
        
        <div class="preset-buttons">
            <button onclick="sendPreset('Привет!')">Привет!</button>
            <button onclick="sendPreset('Как дела?')">Как дела?</button>
            <button onclick="sendPreset('Русский текст')">Русский текст</button>
            <button onclick="sendPreset('ESP8266')">ESP8266</button>
        </div>
        
        <div class="status" id="status">
            Введите текст и нажмите Отправить
        </div>

        <div class="led-control">
            <h3>💡 Управление светодиодом</h3>
            <button onclick="toggleLED()" id="ledButton" style="background-color: #4CAF50;">🔆 Включить</button>
        </div>
    </div>

    <script>
        let ledState = false;  // Переменная для хранения состояния светодиода
        let statusInterval = null;
        let textInterval = null;
        let sensorInterval = null;
        
        function updateStatus(msg, isError) {
            const statusDiv = document.getElementById('status');
            statusDiv.innerHTML = msg;
            statusDiv.style.background = isError ? 'rgba(244,67,54,0.3)' : 'rgba(76,175,80,0.3)';
            setTimeout(() => {
                statusDiv.style.background = 'rgba(255,255,255,0.2)';
            }, 2000);
        }
        
        // Функция обновления UI светодиода
        function updateLEDUI(isOn) {
            const ledButton = document.getElementById('ledButton');
            
            if (isOn) {
                ledButton.innerHTML = '⛔ Выключить';
                ledButton.style.backgroundColor = '#f44336';
                ledState = true;
            } else {
                ledButton.innerHTML = '🔆 Включить';
                ledButton.style.backgroundColor = '#4CAF50';
                ledState = false;
            }
        }

        // Функция переключения светодиода (ИСПРАВЛЕНА)
        async function toggleLED() {
            try {
                // Отправляем запрос на переключение
                const response = await fetch('/led/toggle');
                const data = await response.text();
                
                if (response.ok) {
                    // Обновляем UI в зависимости от ответа сервера
                    if (data === "ON") {
                        updateLEDUI(true);
                        updateStatus('✅ LED включен');
                    } else if (data === "OFF") {
                        updateLEDUI(false);
                        updateStatus('❌ LED выключен');
                    }
                } else {
                    updateStatus('❌ Ошибка при управлении LED', true);
                }
            } catch (error) {
                updateStatus('❌ Ошибка соединения: ' + error.message, true);
            }
        }
        
        // Функция для получения текущего состояния LED
        async function fetchLEDStatus() {
            try {
                const response = await fetch('/led/status');
                if (response.ok) {
                    const data = await response.text();
                    updateLEDUI(data === "ON");
                }
            } catch (error) {
                console.error('Ошибка получения статуса LED:', error);
            }
        }

        // Функция для получения текущего состояния датчика наличия воды в баке
        async function fetchSensorStatus() {
            try {
                const response = await fetch('/sensor/status');
                if (response.ok) {
                    const data = await response.json();
                    const sensorDiv = document.getElementById('sensorStatus');
                    
                    if (data.state === "NO_LIQUID") {
                        sensorDiv.innerHTML = '❌ ЖИДКОСТИ НЕТ';
                        sensorDiv.className = 'sensor-value warning';
                    } else {
                        sensorDiv.innerHTML = '✅ ЖИДКОСТЬ ЕСТЬ';
                        sensorDiv.className = 'sensor-value ok';
                    }
                }
            } catch (error) {
                console.error('Ошибка получения статуса датчика:', error);
            }
        }

        async function sendMessage() {
            const input = document.getElementById('messageInput');
            const text = input.value.trim();
            
            if (!text) {
                updateStatus('❌ Введите текст!', true);
                return;
            }
            
            if (text.length > 64) {
                updateStatus('❌ Текст слишком длинный!', true);
                return;
            }
            
            try {
                const response = await fetch('/update?text=' + encodeURIComponent(text));
                const data = await response.text();
                if (response.ok) {
                    updateStatus('✅ Отправлено: ' + text);
                    document.getElementById('currentText').innerText = text;
                    input.value = '';
                } else {
                    updateStatus('❌ Ошибка: ' + data, true);
                }
            } catch (error) {
                updateStatus('❌ Ошибка соединения', true);
            }
        }
        
        async function clearDisplay() {
            try {
                const response = await fetch('/clear');
                if (response.ok) {
                    updateStatus('🗑 Дисплей очищен');
                    document.getElementById('currentText').innerText = '[пусто]';
                    document.getElementById('messageInput').value = '';
                }
            } catch (error) {
                updateStatus('❌ Ошибка', true);
            }
        }
        
        async function sendPreset(text) {
            document.getElementById('messageInput').value = text;
            sendMessage();
        }
        
        async function loadCurrentText() {
            try {
                const response = await fetch('/current');
                const text = await response.text();
                document.getElementById('currentText').innerText = text || '[пусто]';
            } catch (error) {
                console.error('Ошибка загрузки');
            }
        }
        
        // Очистка интервалов при загрузке страницы
        function startIntervals() {
            if (textInterval) clearInterval(textInterval);
            if (statusInterval) clearInterval(statusInterval);
            if (sensorInterval) clearInterval(sensorInterval);
            
            textInterval = setInterval(loadCurrentText, 5000); // Обновляем статус каждые 5 секунды
            statusInterval = setInterval(fetchLEDStatus, 3000); // Обновляем статус каждые 3 секунды
            sensorInterval = setInterval(fetchSensorStatus, 1000); // Обновляем датчик каждую секунду

        }
        
        // Инициализация
        loadCurrentText();
        fetchLEDStatus(); // Получаем статус LED при загрузке
        fetchSensorStatus(); // Получаем статус датчика при загрузке
        startIntervals();
    </script>
</body>
</html>
)rawliteral";

// ========== Функция отображения текста на OLED (с поддержкой UTF-8) ==========
void updateOLED(const String &text) {
  u8g2.clearBuffer();  // Очищаем буфер

  // Выбираем шрифт с поддержкой кириллицы
  // Можно заменить на любой из списка ниже
  u8g2.setFont(u8g2_font_6x13_t_cyrillic);  // Универсальный шрифт 16px

  // Альтернативные шрифты с кириллицей (можно менять в u8g2.setFont):
  // u8g2_font_unifont_t_cyrillic      - универсальный, 16px (рекомендую)
  // u8g2_font_6x13_t_cyrillic         - маленький, 6x13px
  // u8g2_font_9x15_t_cyrillic         - средний, 9x15px
  // u8g2_font_10x20_t_cyrillic        - крупный, 10x20px
  // u8g2_font_cu12_t_cyrillic         - похож на Courier
  // u8g2_font_inr24_t_cyrillic        - очень крупный, 24px
  // u8g2_font_inr30_t_cyrillic        - огромный, 30px
  // u8g2_font_wqy16_t_gb2312b         - китайский, но поддерживает кириллицу

  if (text.length() == 0 || text == "[пусто]") {
    // Если текста нет — показываем статус
    u8g2.setFont(u8g2_font_6x13_t_cyrillic);
    u8g2.drawUTF8(0, 12, "--- OLED ---");
    u8g2.drawUTF8(0, 28, "Готов к работе");
    //u8g2.drawUTF8(0, 44, "Подключитесь к");
    // Отображаем статус датчика жидкости
    if (liquidSensorState) {
      u8g2.drawUTF8(0, 44, "Жидкость: ЕСТЬ");
    } else {
      u8g2.drawUTF8(0, 44, "Жидкость: НЕТ");
    }
    String wifiText = "WiFi: ";
    wifiText += ssid;
    u8g2.drawUTF8(0, 60, wifiText.c_str());
  } else {
    // Отображаем русский текст с автоматическим переносом
    // Максимум ~21 символ в строке для 128px (зависит от шрифта)
    int maxChars = 38;

    if (text.length() <= maxChars) {
      // Короткий текст — по центру
      int x = (128 - u8g2.getUTF8Width(text.c_str())) / 2;
      int y = 32;
      u8g2.drawUTF8(x, y, text.c_str());

      // Добавляем маленький индикатор датчика внизу
      u8g2.setFont(u8g2_font_6x13_t_cyrillic);
      if (liquidSensorState) {
        u8g2.drawUTF8(0, 60, "+");
      } else {
        u8g2.drawUTF8(0, 60, "-");
      }
    } else {
      // Длинный текст — с переносом
      String remaining = text;
      int line = 1;
      while (remaining.length() > maxChars && line < 4) {
        String lineText = remaining.substring(0, maxChars);
        u8g2.drawUTF8(0, 16 + line * 16, lineText.c_str());
        remaining = remaining.substring(maxChars);
        line++;
      }
      if (remaining.length() > 0 && line < 4) {
        u8g2.drawUTF8(0, 16 + line * 16, remaining.c_str());
      }
    }
  }

  u8g2.sendBuffer();  // Отправляем буфер на дисплей
}

// ========== Функция чтения датчика жидкости ==========
void readLiquidSensor() {
  bool newState = digitalRead(PIN_SENSOR_LIQUID);

  if (newState != liquidSensorState) {
    liquidSensorState = newState;
    Serial.print("Состояние датчика жидкости изменено: ");
    Serial.println(liquidSensorState ? "Жидкость ЕСТЬ" : "Жидкости НЕТ");

    // Обновляем дисплей при изменении состояния
    if (displayText.length() == 0 || displayText == "[пусто]") {
      updateOLED("");
    } else {
      updateOLED(displayText);
    }
  }
}

void setup() {
  Serial.begin(115200);
  Serial.println();
  Serial.println("Запуск ESP8266 OLED Display (РУССКИЙ)...");

  // Инициализация дисплея U8g2
  u8g2.begin();
  u8g2.enableUTF8Print();  // Включаем поддержку UTF-8 [citation:5]
  u8g2.clearBuffer();
  u8g2.setFont(u8g2_font_6x13_t_cyrillic);
  u8g2.drawUTF8(0, 0, "Загрузка...");
  u8g2.sendBuffer();

  // Настройка WiFi в режиме точки доступа
  WiFi.softAP(ssid, password);
  Serial.print("Точка доступа создана: ");
  Serial.println(ssid);
  Serial.print("IP адрес: ");
  Serial.println(WiFi.softAPIP());

  // Отображаем информацию на OLED
  updateOLED("");

  // Управление светодиодом и 12В на насос
  pinMode(LED_PIN, OUTPUT);  // Устанавливаем пин светодиода как выход
  digitalWrite(LED_PIN, LOW);

  // Датчик наличия воды в баке
  pinMode(PIN_SENSOR_LIQUID, INPUT_PULLUP);  // Используем INPUT_PULLUP для стабильности
  Serial.println("Датчик жидкости настроен на D6 (GPIO12)");

  // Первое чтение датчика
  liquidSensorState = digitalRead(PIN_SENSOR_LIQUID);
  Serial.print("Начальное состояние датчика: ");
  Serial.println(liquidSensorState ? "Жидкость ЕСТЬ" : "Жидкости НЕТ");

  // Отображаем информацию на OLED
  updateOLED("");

  // ========== ВЕБ-МАРШРУТЫ ==========
  // Настройка веб-маршрутов
  server.on("/", HTTP_GET, [](AsyncWebServerRequest *request) {
    request->send_P(200, "text/html", index_html);
  });

  server.on("/update", HTTP_GET, [](AsyncWebServerRequest *request) {
    if (request->hasParam("text")) {
      displayText = request->getParam("text")->value();
      updateOLED(displayText);
      Serial.print("Обновлен текст: ");
      Serial.println(displayText);
      request->send(200, "text/plain", "OK");
    } else {
      request->send(400, "text/plain", "Missing text parameter");
    }
  });

  server.on("/clear", HTTP_GET, [](AsyncWebServerRequest *request) {
    displayText = "";
    updateOLED("");
    Serial.println("Дисплей очищен");
    request->send(200, "text/plain", "OK");
  });

  server.on("/current", HTTP_GET, [](AsyncWebServerRequest *request) {
    request->send(200, "text/plain", displayText);
  });

  // Маршрут для переключения светодиода + насоса
  server.on("/led/toggle", HTTP_GET, [](AsyncWebServerRequest *request) {
    // Инвертируем состояние одной строкой
    digitalWrite(LED_PIN, !digitalRead(LED_PIN));

    // Автоматическое отображение предупреждения если нет жидкости
    if (!liquidSensorState && digitalRead(LED_PIN) == HIGH) {
      Serial.println("ВНИМАНИЕ: Попытка включить насос при отсутствии жидкости!");
    }

    // Отправляем ответ в зависимости от нового состояния
    if (digitalRead(LED_PIN) == HIGH) {
      Serial.println("LED turned ON");
      request->send(200, "text/plain", "ON");
    } else {
      Serial.println("LED turned OFF");
      request->send(200, "text/plain", "OFF");
    }
  });

  // Маршрут для получения статуса светодиода
  server.on("/led/status", HTTP_GET, [](AsyncWebServerRequest *request) {
    if (digitalRead(LED_PIN) == HIGH) {
      request->send(200, "text/plain", "ON");
    } else {
      request->send(200, "text/plain", "OFF");
    }
  });

  // Получение статуса датчика жидкости
  server.on("/sensor/status", HTTP_GET, [](AsyncWebServerRequest *request) {
    String jsonResponse = "{\"state\": \"" + String(liquidSensorState ? "LIQUID" : "NO_LIQUID") + "\"}";
    request->send(200, "application/json", jsonResponse);
  });

  server.begin();
  Serial.println("HTTP сервер запущен");
}

void loop() {
  // Защита от работы насоса без жидкости
  if (digitalRead(LED_PIN) == HIGH && !liquidSensorState) {
    digitalWrite(LED_PIN, LOW);
    Serial.println("АВАРИЙНОЕ ОТКЛЮЧЕНИЕ: насос выключен из-за отсутствия жидкости!");
  }
  // Читаем датчик жидкости с интервалом для стабильности
  unsigned long currentMillis = millis();
  if (currentMillis - lastSensorRead >= sensorReadInterval) {
    lastSensorRead = currentMillis;
    readLiquidSensor();
  }

  // Всё работает асинхронно
  delay(10);
}