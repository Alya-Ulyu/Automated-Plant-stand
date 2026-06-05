/*
   ESP8266 NodeMCU + OLED Display
   ПОДДЕРЖКА РУССКОГО ЯЗЫКА через библиотеку U8g2
   Управление с телефона через WiFi
*/

#include <ESP8266WiFi.h>
#include <ESPAsyncWebServer.h>
#include <U8g2lib.h>
#include <Wire.h>    // I2C библиотека
#include <RTClib.h>  // Библиотека для работы с DS3231


#define WATER_PIN 13          // D7
#define PIN_SENSOR_LIQUID 12  // D6

// Настройки WiFi точки доступа
const char *ssid = "AutoPlantStand";
const char *password = "12345678";

// Настройки подключения к WiFi
//const char *ssid_WiFi = "Cressfather";
//const char *password_WiFi = "a1120112A";
// Переменные для хранения учётных данных
String saved_ssid = "";
String saved_password = "";
bool wifi_connected = false;
unsigned long wifi_connect_time = 0;

// Объявляем объект для работы с часами
RTC_DS3231 rtc;

// Инициализация дисплея (I2C, адрес 0x3C)
// U8G2_R0 - без поворота, U8G2_R1/R2/R3 для поворота
U8G2_SSD1306_128X64_NONAME_F_HW_I2C u8g2(U8G2_R0, /* reset=*/U8X8_PIN_NONE);

// Создаём веб-сервер
AsyncWebServer server(80);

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
    <title>Automated Plant stand</title>
    <style>
        * {
            box-sizing: border-box;
        }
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
        .datatime-preview {
            font-size: 1em;
            margin-bottom: 20px;
            line-height: 1.5;
        }
        h1 {
            font-size: 2em;
            margin-top: 0px;
            margin-bottom: 30px;
        }
        h2 {
            font-size: 1.5em;
            margin: 20px 0 10px 0;
            color: #ddd;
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
        .status {
            margin-top: 20px;
            padding: 10px;
            background: rgba(255,255,255,0.2);
            border-radius: 10px;
            font-size: 14px;
        }
        .water-control {
            margin-top: 20px;
            padding-top: 20px;
        }
        .water-status {
            display: inline-block;
            width: 20px;
            height: 20px;
            border-radius: 50%;
            margin-left: 10px;
            vertical-align: middle;
        }
        .water-status.on {
            background-color: #4CAF50;
            box-shadow: 0 0 10px #4CAF50;
        }
        .water-status.off {
            background-color: #666;
        }
        .water-control {
            margin-top: 20px;
            padding: 15px;
            background: rgba(0,0,0,0.5);
            border-radius: 15px;
            line-height: 1.5;
        }
        .water-control h3 {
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
        .time-inputs {
            display: flex;
            gap: 10px;
            flex-wrap: wrap;
            font-size: 0.8em;
        }
        .time-inputs input {
            width: 65px;
            padding: 5px 8px;   /* уменьшаем внутренние отступы (верх/низ, лево/право) */
            font-size: 14px;    /* можно уменьшить шрифт */
            height: 30px;       /* явно задать высоту */
            line-height: 1;     /* убираем лишнюю высоту строки */
        }
        button.NTP {
            background: #2196F3;
        }
        .wifi-config {
            margin-top: 20px;
            padding: 15px;
            background: rgba(0,0,0,0.3);
            border-radius: 15px;
        }
        .wifi-form input {
            width: 100%;
            margin: 8px 0;
            padding: 12px;
            border: none;
            border-radius: 25px;
            text-align: center;
        }
        .wifi-status {
            margin-top: 10px;
            padding: 8px;
            border-radius: 10px;
            font-size: 12px;
        }
        .wifi-list {
            margin-top: 10px;
            max-height: 200px;
            overflow-y: auto;
        }
        .wifi-list button {
            display: block;
            width: 100%;
            margin: 5px 0;
            padding: 8px;
            background: rgba(255,255,255,0.2);
            text-align: left;
        }
        @media (max-width: 480px) {
            body { padding: 10px; }
            datatime-preview { font-size: 1.5em; }
        }
    </style>
</head>
<body>
    <div class="container">
        <h1>Управление стойкой</h1>

        <!-- Отображение текущего времени с RTC -->
        <div class="datatime-preview">
            <strong>📅 Текущая дата:</strong>
            <span id="rtcDate">Загрузка...</span>
            <br>
            <strong>⏰ Текущее время:</strong>
            <span id="rtcTime">Загрузка...</span>
        </div>

        <!-- Все по воде -->
        <table class="water-control">
            <tr>
                <td><h3>💧 Датчик жидкости</h3></td>
                <td><div id="sensorStatus" class="sensor-value">Нет информации</div></td>
            </tr>
            <tr>
                <td><h3>⛽ Управление насосом</h3></td>
                <td><button onclick="toggleWATER()" id="waterButton" style="background-color: #4CAF50;">✅ Включить</button></td>
            </tr>
        </table> 

        <!-- Блок статуса -->
        <div class="status" id="status">
            Готов к работе
        </div>

        <hr style="border: none; height: 2px; background-color: white; margin: 20px 0;">

        <!-- Блок установки времени -->
        <h2>⚙️ Установка даты и времени</h2>
        <table class="time-inputs">
            <tr>
                <td><strong>Установка даты:</strong></td>
                <td><input type="number" id="day" placeholder="День" value="1" min="1" max="31"></td>
                <td><input type="number" id="month" placeholder="Месяц" value="1" min="1" max="12"></td>
                <td><input type="number" id="year" placeholder="Год" value="2026" min="2000" max="2099"></td>
            </tr>
            <tr>
                <td><strong>Установка времени:</strong></td>
                <td><input type="number" id="hour" placeholder="Час" value="0" min="0" max="23"></td>
                <td><input type="number" id="minute" placeholder="Мин" value="0" min="0" max="59"></td>
                <td><input type="number" id="second" placeholder="Сек" value="0" min="0" max="59"></td>
            </tr>
        </table>
        <div>
            <button onclick="setRTCtime()" style="background-color: #FF9800;">📅 Установка даты и времени</button>
            <button onclick="syncFromNTP()" class="NTP">🌐 Синхронизация даты и времени с интернетом</button>
        </div>

        <div class="wifi-config">
            <h2>🌐 Настройка WiFi</h2>
            <div class="wifi-form">
                <input type="text" id="ssidInput" placeholder="SSID (имя WiFi сети)" maxlength="32">
                <input type="password" id="passwordInput" placeholder="Пароль WiFi" maxlength="63">
                <button onclick="connectWiFi()">🔌 Подключиться к WiFi</button>
                <button onclick="scanWiFi()">📡 Сканировать сети</button>
            </div>
            <div id="wifiStatus" class="wifi-status"></div>
            <div id="wifiList" class="wifi-list"></div>
        </div>
    </div>

    <script>
        let waterState = false;  // Переменная для хранения состояния светодиода
        let statusInterval = null;
        let textInterval = null;
        let sensorInterval = null;
        let timeInterval = null;
        let dataInterval = null;
        
        function updateStatus(msg, isError) {
            const statusDiv = document.getElementById('status');
            statusDiv.innerHTML = msg;
            statusDiv.style.background = isError ? 'rgba(244,67,54,0.3)' : 'rgba(76,175,80,0.3)';
            setTimeout(() => {
                statusDiv.style.background = 'rgba(255,255,255,0.2)';
            }, 2000);
        }
        
        // Функция обновления UI Насоса
        function updateWATERUI(isOn) {
            const waterButton = document.getElementById('waterButton');
            
            if (isOn) {
                waterButton.innerHTML = '⛔ Выключить';
                waterButton.style.backgroundColor = '#f44336';
                waterState = true;
            } else {
                waterButton.innerHTML = '✅ Включить';
                waterButton.style.backgroundColor = '#4CAF50';
                waterState = false;
            }
        }

        // Функция переключения светодиода + насоса
        async function toggleWATER() {
            try {
                // Отправляем запрос на переключение
                const response = await fetch('/water/toggle');
                const data = await response.text();
                
                if (response.ok) {
                    // Обновляем UI в зависимости от ответа сервера
                    if (data === "ON") {
                        updateWATERUI(true);
                        updateStatus('✅ Насос включен');
                    } else if (data === "OFF") {
                        updateWATERUI(false);
                        updateStatus('❌ Насос выключен');
                    }
                } else {
                    updateStatus('❌ Ошибка при управлении Насосом', true);
                }
            } catch (error) {
                updateStatus('❌ Ошибка соединения: ' + error.message, true);
            }
        }
        
        // Функция для получения текущего состояния Насоса
        async function fetchWATERStatus() {
            try {
                const response = await fetch('/water/status');
                if (response.ok) {
                    const data = await response.text();
                    updateWATERUI(data === "ON");
                }
            } catch (error) {
                console.error('Ошибка получения статуса Насоса:', error);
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
                        sensorDiv.innerHTML = '⛔ ЖИДКОСТИ НЕТ';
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

        // Функция получения текущего времени с RTC
        async function loadRTCTime() {
            try {
                const response = await fetch('/rtc/time');
                if (response.ok) {
                    const data = await response.text();
                    document.getElementById('rtcTime').innerText = data;
                }
            } catch (error) {
                document.getElementById('rtcTime').innerText = 'Ошибка связи';
            }
        }

        // Функция получения текущей даты с RTC
        async function loadRTCData() {
            try {
                const response = await fetch('/rtc/data');
                if (response.ok) {
                    const data = await response.text();
                    document.getElementById('rtcDate').innerText = data;
                }
            } catch (error) {
                document.getElementById('rtcDate').innerText = 'Ошибка связи';
            }
        }

        // Функция установки времени RTC
        async function setRTCtime() {
            const year = document.getElementById('year').value;
            const month = document.getElementById('month').value;
            const day = document.getElementById('day').value;
            const hour = document.getElementById('hour').value;
            const minute = document.getElementById('minute').value;
            const second = document.getElementById('second').value;
            
            const url = `/rtc/set?year=${year}&month=${month}&day=${day}&hour=${hour}&minute=${minute}&second=${second}`;
            
            try {
                const response = await fetch(url);
                const result = await response.text();
                if (response.ok) {
                    updateStatus('✅ Время установлено: ' + result);
                    loadRTCTime(); // Обновляем отображение
                    loadRTCData();
                } else {
                    updateStatus('❌ Ошибка: ' + result, true);
                }
            } catch (error) {
                updateStatus('❌ Ошибка соединения', true);
            }
        }
        
        // Синхронизация с NTP сервером
        async function syncFromNTP() {
            updateStatus('⏳ Синхронизация с NTP...');
            try {
                const response = await fetch('/rtc/ntp-sync');
                const result = await response.text();
                if (response.ok) {
                    updateStatus('✅ ' + result);
                    loadRTCTime();
                    loadRTCData();
                } else {
                    updateStatus('❌ Ошибка: ' + result, true);
                }
            } catch (error) {
                updateStatus('❌ Ошибка синхронизации', true);
            }
        }
        
        // Заполнение полей текущим временем
        async function fillCurrentTime() {
            try {
                const response = await fetch('/rtc/time-json');
                if (response.ok) {
                    const time = await response.json();
                    document.getElementById('year').value = time.year;
                    document.getElementById('month').value = time.month;
                    document.getElementById('day').value = time.day;
                    document.getElementById('hour').value = time.hour;
                    document.getElementById('minute').value = time.minute;
                    document.getElementById('second').value = time.second;
                    updateStatus('📅 Поля заполнены текущим временем');
                }
            } catch (error) {
                console.error('Ошибка получения времени');
            }
        }

        // ========== Функции для управления WiFi ==========
        // Подключение к WiFi через GET
        // Функция подключения к WiFi
        async function connectWiFi() {
            const ssid = document.getElementById('ssidInput').value.trim();
            const password = document.getElementById('passwordInput').value.trim();
            
            console.log("Connecting to:", ssid);  // Отладка
            
            if (!ssid) {
                updateStatus('❌ Введите SSID!', true);
                return;
            }
            
            updateStatus('⏳ Подключение к ' + ssid + '...');
            
            try {
                // Используем GET запрос - параметры правильные: ssid и password
                const url = `/connect-wifi?ssid=${encodeURIComponent(ssid)}&password=${encodeURIComponent(password)}`;
                console.log("URL:", url);  // Отладка
                
                const response = await fetch(url);
                const result = await response.text();
                
                console.log("Response:", response.status, result);  // Отладка
                
                if (response.ok) {
                    updateStatus('✅ ' + result);
                    // Проверяем подключение через 5 секунд
                    setTimeout(checkWiFiConnection, 5000);
                } else {
                    updateStatus('❌ ' + result, true);
                }
            } catch (error) {
                console.error("Error:", error);  // Отладка
                updateStatus('❌ Ошибка соединения: ' + error.message, true);
            }
        }

        // Функция проверки подключения
        async function checkWiFiConnection() {
            try {
                const response = await fetch('/wifi-status');
                const status = await response.text();
                console.log("WiFi status:", status);
                
                if (status.includes('Connected')) {
                    updateStatus('✅ Успешно подключено к WiFi!');
                } else {
                    updateStatus('⚠️ Подключение не установлено. Проверьте пароль.', true);
                }
            } catch (error) {
                console.error("Status check error:", error);
            }
        }

        // Сканирование WiFi сетей
        async function scanWiFi() {
            updateStatus('📡 Сканирование WiFi сетей...');
            document.getElementById('wifiList').innerHTML = '⏳ Поиск сетей...';
            
            try {
                const response = await fetch('/scan-wifi');
                const networks = await response.json();
                
                if (networks.length === 0) {
                    document.getElementById('wifiList').innerHTML = '❌ Сети не найдены';
                    return;
                }
                
                let html = '<h4>📡 Доступные сети:</h4>';
                networks.forEach(network => {
                    const strength = network.rssi > -50 ? '📶' : (network.rssi > -70 ? '📶' : '📶');
                    html += `<button onclick="selectNetwork('${network.ssid.replace(/'/g, "\\'")}')">
                                ${strength} ${network.ssid} (${network.rssi} dBm)
                            </button>`;
                });
                document.getElementById('wifiList').innerHTML = html;
                updateStatus('✅ Найдено ' + networks.length + ' сетей');
                
            } catch (error) {
                document.getElementById('wifiList').innerHTML = '❌ Ошибка сканирования';
                updateStatus('❌ Ошибка сканирования', true);
            }
        }

        // Выбор сети из списка
        function selectNetwork(ssid) {
            document.getElementById('ssidInput').value = ssid;
            document.getElementById('passwordInput').focus();
            updateStatus('📡 Выбрана сеть: ' + ssid);
        }

        // Получение статуса WiFi
        async function getWiFiStatus() {
            try {
                const response = await fetch('/wifi-status');
                const status = await response.text();
                const statusDiv = document.getElementById('wifiStatus');
                
                if (status.includes('Connected')) {
                    statusDiv.innerHTML = '✅ ' + status;
                    statusDiv.style.background = 'rgba(76,175,80,0.3)';
                } else {
                    statusDiv.innerHTML = '❌ ' + status;
                    statusDiv.style.background = 'rgba(244,67,54,0.3)';
                }
            } catch (error) {
                console.error('Ошибка получения статуса WiFi');
            }
        }

        // Загрузка сохранённых данных
        function loadSavedWiFi() {
            const savedSsid = localStorage.getItem('saved_ssid');
            const savedPassword = localStorage.getItem('saved_password');
            
            if (savedSsid) {
                document.getElementById('ssidInput').value = savedSsid;
                if (savedPassword) {
                    document.getElementById('passwordInput').value = savedPassword;
                }
            }
        }

        // Очистка интервалов при загрузке страницы
        function startIntervals() {
            if (textInterval) clearInterval(textInterval);
            if (statusInterval) clearInterval(statusInterval);
            if (sensorInterval) clearInterval(sensorInterval);
        
            statusInterval = setInterval(fetchWATERStatus, 3000);
            sensorInterval = setInterval(fetchSensorStatus, 1000);
            timeInterval = setInterval(loadRTCTime, 1000);
            dataInterval = setInterval(loadRTCData, 1000);
        }
    
        // Инициализация
        function init() {
            fetchWATERStatus();
            fetchSensorStatus();
            loadRTCTime();
            loadRTCData();
            startIntervals();
            setTimeout(fillCurrentTime, 500);
            setTimeout(() => {
                scanWiFi();
            }, 1000);
            loadSavedWiFi();
            getWiFiStatus();
            setInterval(getWiFiStatus, 5000);  // Обновляем статус каждые 5 секунд
        }
    
        // Запускаем инициализацию после загрузки страницы
        init();
    </script>
</body>
</html>
)rawliteral";

// ========== Функция отображения текста на OLED (с поддержкой UTF-8) ==========
void updateOLED() {
  u8g2.clearBuffer();  // Очищаем буфер

  DateTime now = rtc.now();  // Получаем текущее время с RTC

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

  // Выводим дату и время в верхней части экрана
  char dateBuffer[20];
  char timeBuffer[20];
  sprintf(dateBuffer, "%02d.%02d.%04d", now.day(), now.month(), now.year());
  sprintf(timeBuffer, "%02d:%02d:%02d", now.hour(), now.minute(), now.second());
  u8g2.drawUTF8(0, 10, dateBuffer);
  u8g2.drawUTF8(80, 10, timeBuffer);

  // Разделительная линия
  u8g2.drawLine(0, 14, 128, 14);

  u8g2.drawUTF8(0, 28, "Готов к работе");

  // Отображаем статус датчика жидкости
  if (liquidSensorState) {
    u8g2.drawUTF8(0, 44, "Жидкость: ЕСТЬ");
  } else {
    u8g2.drawUTF8(0, 44, "Жидкость: НЕТ");
  }
  String wifiText = "WiFi: ";
  wifiText += ssid;
  u8g2.drawUTF8(0, 60, wifiText.c_str());

  u8g2.sendBuffer();  // Отправляем буфер на дисплей
}

// ========== Функция чтения датчика жидкости ==========
void readLiquidSensor() {
  bool newState = digitalRead(PIN_SENSOR_LIQUID);

  if (newState != liquidSensorState) {
    liquidSensorState = newState;
    Serial.print("Состояние датчика жидкости изменено: ");
    Serial.println(liquidSensorState ? "Жидкость ЕСТЬ" : "Жидкости НЕТ");

    updateOLED();
  }
}

// Новая функция для отображения времени с RTC
void displayRtcTime() {
  // Получаем текущее время с DS3231
  DateTime now = rtc.now();

  // Создаем строку для времени и даты, например "12:34:56"
  String timeStr = String(now.hour()) + ":" + String(now.minute()) + ":" + String(now.second());
  String dateStr = String(now.day()) + "." + String(now.month()) + "." + String(now.year());

  // Используем ваш объект u8g2 для вывода текста на дисплей
  u8g2.setFont(u8g2_font_6x13_t_cyrillic);  // Выбираем шрифт для времени

  // Например, выведем время в правом верхнем углу
  u8g2.setCursor(80, 12);  // Позиция: x=80, y=12
  u8g2.print(timeStr);

  // Можно также вывести дату
  u8g2.setCursor(0, 12);
  u8g2.print(dateStr);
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

  // Подключаемся к WiFi для интернета
  //WiFi.begin(ssid_WiFi, password_WiFi);
  WiFi.mode(WIFI_AP_STA);  // Dual режим!
  // Настройка WiFi в режиме точки доступа
  WiFi.softAP(ssid, password);
  Serial.print("Точка доступа создана: ");
  Serial.println(ssid);
  Serial.print("IP адрес: ");
  Serial.println(WiFi.softAPIP());

  // Инициализация RTC DS3231
  if (!rtc.begin()) {
    Serial.println("Ошибка: DS3231 не найден!");
    u8g2.clearBuffer();
    u8g2.setFont(u8g2_font_6x13_t_cyrillic);
    u8g2.drawUTF8(0, 20, "RTC не найден!");
    u8g2.sendBuffer();
  } else {
    Serial.println("RTC DS3231 найден");

    // Проверяем, нужно ли установить время по умолчанию
    if (rtc.lostPower()) {
      Serial.println("RTC потерял питание! Устанавливаем время компиляции");
      rtc.adjust(DateTime(F(__DATE__), F(__TIME__)));
    }
  }

  // Управление 12В на насос
  pinMode(WATER_PIN, OUTPUT);  // Устанавливаем пин светодиода как выход
  digitalWrite(WATER_PIN, LOW);

  // Датчик наличия воды в баке
  pinMode(PIN_SENSOR_LIQUID, INPUT_PULLUP);  // Используем INPUT_PULLUP для стабильности
  Serial.println("Датчик жидкости настроен на D6 (GPIO12)");

  // Первое чтение датчика
  liquidSensorState = digitalRead(PIN_SENSOR_LIQUID);
  Serial.print("Начальное состояние датчика: ");
  Serial.println(liquidSensorState ? "Жидкость ЕСТЬ" : "Жидкости НЕТ");

  // Отображаем информацию на OLED
  updateOLED();

  // Пытаемся подключиться к сохранённой WiFi сети
  if (saved_ssid.length() > 0) {
    Serial.print("Попытка подключения к сохранённой сети: ");
    Serial.println(saved_ssid);
    WiFi.begin(saved_ssid.c_str(), saved_password.c_str());

    int attempts = 0;
    while (WiFi.status() != WL_CONNECTED && attempts < 20) {
      delay(500);
      Serial.print(".");
      attempts++;
    }

    if (WiFi.status() == WL_CONNECTED) {
      Serial.println("\nПодключено к WiFi!");
      Serial.print("IP адрес: ");
      Serial.println(WiFi.localIP());

      // Обновляем дисплей
      updateOLED();
    } else {
      Serial.println("\nНе удалось подключиться к сохранённой сети");
    }
  }

  // ========== ВЕБ-МАРШРУТЫ ==========
  // Настройка веб-маршрутов
  server.on("/", HTTP_GET, [](AsyncWebServerRequest *request) {
    request->send_P(200, "text/html", index_html);
  });

  // Маршрут для переключения светодиода + насоса
  server.on("/water/toggle", HTTP_GET, [](AsyncWebServerRequest *request) {
    // Инвертируем состояние одной строкой
    digitalWrite(WATER_PIN, !digitalRead(WATER_PIN));

    // Автоматическое отображение предупреждения если нет жидкости
    if (!liquidSensorState && digitalRead(WATER_PIN) == HIGH) {
      Serial.println("ВНИМАНИЕ: Попытка включить насос при отсутствии жидкости!");
    }

    // Отправляем ответ в зависимости от нового состояния
    if (digitalRead(WATER_PIN) == HIGH) {
      Serial.println("WATER turned ON");
      request->send(200, "text/plain", "ON");
    } else {
      Serial.println("WATER turned OFF");
      request->send(200, "text/plain", "OFF");
    }
  });

  // Маршрут для получения статуса светодиода
  server.on("/water/status", HTTP_GET, [](AsyncWebServerRequest *request) {
    if (digitalRead(WATER_PIN) == HIGH) {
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

  // ========== МАРШРУТЫ ДЛЯ RTC ==========
  // Получение времени в текстовом формате
  server.on("/rtc/time", HTTP_GET, [](AsyncWebServerRequest *request) {
    DateTime now = rtc.now();
    char buffer[30];
    sprintf(buffer, "%02d:%02d:%02d", now.hour(), now.minute(), now.second());  //%02d.%02d.%04d now.day(), now.month(), now.year(),
    request->send(200, "text/plain", buffer);
  });

  // Получение времени в текстовом формате
  server.on("/rtc/data", HTTP_GET, [](AsyncWebServerRequest *request) {
    DateTime now = rtc.now();
    char buffer[30];
    sprintf(buffer, "%02d.%02d.%04d", now.day(), now.month(), now.year());
    request->send(200, "text/plain", buffer);
  });

  // Получение времени в JSON для заполнения формы
  server.on("/rtc/time-json", HTTP_GET, [](AsyncWebServerRequest *request) {
    DateTime now = rtc.now();
    char buffer[150];
    sprintf(buffer, "{\"year\":%d,\"month\":%d,\"day\":%d,\"hour\":%d,\"minute\":%d,\"second\":%d}",
            now.year(), now.month(), now.day(),
            now.hour(), now.minute(), now.second());
    request->send(200, "application/json", buffer);
  });

  // Установка времени
  server.on("/rtc/set", HTTP_GET, [](AsyncWebServerRequest *request) {
    int year = 2026, month = 1, day = 1;
    int hour = 12, minute = 0, second = 0;

    if (request->hasParam("year")) year = request->getParam("year")->value().toInt();
    if (request->hasParam("month")) month = request->getParam("month")->value().toInt();
    if (request->hasParam("day")) day = request->getParam("day")->value().toInt();
    if (request->hasParam("hour")) hour = request->getParam("hour")->value().toInt();
    if (request->hasParam("minute")) minute = request->getParam("minute")->value().toInt();
    if (request->hasParam("second")) second = request->getParam("second")->value().toInt();

    // Валидация
    if (year < 2000 || year > 2099) {
      request->send(400, "text/plain", "Некорректный год");
      return;
    }
    if (month < 1 || month > 12) {
      request->send(400, "text/plain", "Некорректный месяц");
      return;
    }
    if (day < 1 || day > 31) {
      request->send(400, "text/plain", "Некорректный день");
      return;
    }
    if (hour < 0 || hour > 23 || minute < 0 || minute > 59 || second < 0 || second > 59) {
      request->send(400, "text/plain", "Некорректное время");
      return;
    }

    rtc.adjust(DateTime(year, month, day, hour, minute, second));

    char response[50];
    sprintf(response, "%02d.%02d.%04d %02d:%02d:%02d", day, month, year, hour, minute, second);
    request->send(200, "text/plain", response);

    // Обновляем OLED с новым временем
    updateOLED();
  });

  // Синхронизация с NTP сервером
  server.on("/rtc/ntp-sync", HTTP_GET, [](AsyncWebServerRequest *request) {
    // Настраиваем NTP
    configTime(10800, 0, "pool.ntp.org", "time.nist.gov");  // +3 часа для Москвы (10800 - это 3 * 3600 секунд)

    // Ждём получения времени (максимум 10 секунд)
    time_t now = time(nullptr);
    int attempts = 0;
    while (now < 100000 && attempts < 20) {
      delay(500);
      now = time(nullptr);
      attempts++;
    }

    if (now < 100000) {
      request->send(500, "text/plain", "Не удалось получить время от NTP");
      return;
    }

    // Конвертируем time_t в DateTime
    struct tm *timeinfo = localtime(&now);
    rtc.adjust(DateTime(
      timeinfo->tm_year + 1900,
      timeinfo->tm_mon + 1,
      timeinfo->tm_mday,
      timeinfo->tm_hour,
      timeinfo->tm_min,
      timeinfo->tm_sec));

    char buffer[50];
    sprintf(buffer, "Синхронизировано: %02d.%02d.%04d %02d:%02d:%02d",
            timeinfo->tm_mday, timeinfo->tm_mon + 1, timeinfo->tm_year + 1900,
            timeinfo->tm_hour, timeinfo->tm_min, timeinfo->tm_sec);
    request->send(200, "text/plain", buffer);

    // Обновляем OLED
    updateOLED();
  });

  // Маршрут для подключения к WiFi
  server.on("/connect-wifi", HTTP_GET, [](AsyncWebServerRequest *request) {
    String ssid_WiFi = "";
    String password_WiFi = "";

    // Параметры из URL - ПРАВИЛЬНОЕ получение
    if (request->hasParam("ssid")) {
      ssid_WiFi = request->getParam("ssid")->value();
    }

    if (request->hasParam("password")) {
      password_WiFi = request->getParam("password")->value();
    }

    Serial.print("GET SSID: ");
    Serial.println(ssid_WiFi);

    if (ssid_WiFi.length() == 0) {
      request->send(400, "text/plain", "SSID не может быть пустым");
      return;
    }

    saved_ssid = ssid_WiFi;
    saved_password = password_WiFi;

    WiFi.begin(ssid_WiFi.c_str(), password_WiFi.c_str());
    request->send(200, "text/plain", "Подключение к " + ssid_WiFi);
  });

  // Маршрут для проверки статуса подключения
  server.on("/wifi-check", HTTP_GET, [](AsyncWebServerRequest *request) {
    if (WiFi.status() == WL_CONNECTED) {
      request->send(200, "text/plain", "CONNECTED");
    } else {
      request->send(200, "text/plain", "DISCONNECTED");
    }
  });

  // Маршрут для сканирования WiFi сетей
  server.on("/scan-wifi", HTTP_GET, [](AsyncWebServerRequest *request) {
    String json = "[";

    int n = WiFi.scanComplete();
    if (n == -2) {
      WiFi.scanNetworks(true);  // Асинхронное сканирование
      request->send(200, "application/json", "[]");
      return;
    }

    if (n > 0) {
      for (int i = 0; i < n; ++i) {
        if (i > 0) json += ",";
        json += "{";
        json += "\"ssid\":\"" + WiFi.SSID(i) + "\",";
        json += "\"rssi\":" + String(WiFi.RSSI(i)) + ",";
        json += "\"encryption\":" + String(WiFi.encryptionType(i));
        json += "}";
      }
      WiFi.scanDelete();
    }

    json += "]";
    request->send(200, "application/json", json);
  });

  // Маршрут для получения статуса WiFi
  server.on("/wifi-status", HTTP_GET, [](AsyncWebServerRequest *request) {
    if (WiFi.status() == WL_CONNECTED) {
      String status = "Connected to " + WiFi.SSID() + " | IP: " + WiFi.localIP().toString();
      request->send(200, "text/plain", status);
    } else {
      request->send(200, "text/plain", "Not connected to WiFi");
    }
  });

  // Маршрут для отключения от WiFi
  server.on("/disconnect-wifi", HTTP_GET, [](AsyncWebServerRequest *request) {
    WiFi.disconnect();
    request->send(200, "text/plain", "Disconnected from WiFi");
  });

  server.begin();
  Serial.println("HTTP сервер запущен");
}

void loop() {
  // Защита от работы насоса без жидкости
  if (digitalRead(WATER_PIN) == HIGH && !liquidSensorState) {
    digitalWrite(WATER_PIN, LOW);
    Serial.println("АВАРИЙНОЕ ОТКЛЮЧЕНИЕ: насос выключен из-за отсутствия жидкости!");
  }
  // Читаем датчик жидкости с интервалом для стабильности
  unsigned long currentMillis = millis();
  if (currentMillis - lastSensorRead >= sensorReadInterval) {
    lastSensorRead = currentMillis;
    readLiquidSensor();
  }

  static unsigned long lastTimeUpdate = 0;
  // Обновляем дисплей раз в секунду (1000 миллисекунд), чтобы показывать актуальное время
  if (millis() - lastTimeUpdate >= 1000) {
    lastTimeUpdate = millis();
    // Перерисовываем дисплей, вызывая вашу основную функцию отображения
    // Это обновит и время, и текст
    updateOLED();
  }
  // Всё работает асинхронно
  delay(10);
}