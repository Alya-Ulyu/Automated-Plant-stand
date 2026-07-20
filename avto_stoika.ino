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

#define PIN_SENSOR_LIQUID 14  // D5
#define WATER_PIN 13          // D7
#define LIGHT_PIN 15          // D8
#define FLOW_SENSOR_PIN 0        // D3 (GPIO0)
#define FLOW_SENSOR_INTERRUPT 0  // Прерывание для D3


// Переменные для счётчика воды
volatile unsigned long pulseCount = 0;  // Счётчик импульсов
unsigned long lastFlowRead = 0;
const unsigned long flowReadInterval = 1000;  // Обновляем раз в секунду
const float controlFlowRate = 0.005;        // Значение для проверки наличия потока воды
float flowRate = 0;                           // Текущий расход (л/c)
float totalLiters = 0;                        // Общий объём воды (литры)
float flowCalibration = 5200.0;               // Коэффициент для датчика (импульсов/литр)

// ========== СТАТУСЫ СИСТЕМЫ ==========
String systemStatus = "OK";
unsigned long lastDryRunError = 0;

// Настройки WiFi точки доступа
const char *ssid = "AutoPlantStand";
const char *password = "12345678";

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

// ========== ПЕРЕМЕННЫЕ ДЛЯ РАСПИСАНИЯ ==========
struct Schedule_water {
  bool enabled;
  int hour;
  int minute;
  int duration;
};

struct Schedule_light {
  bool enabled;
  int onHour;
  int onMinute;
  int offHour;
  int offMinute;
};


Schedule_water waterSchedule = { false, 12, 30, 5 };      // включение в 12:30 на 5 минут
Schedule_light lightSchedule = { false, 8, 30, 20, 30 };  // включение с 8:30 до 20:30
bool waterAutoRunning = false;
bool lightAutoState = false;
unsigned long waterStartTime = 0;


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
            padding: 15px;
            background: rgba(0,0,0,0.5);
            border-radius: 15px;
            line-height: 1.5;
        }
        .water-control h3 {
            margin: 0 0 10px 0;
        }
        .water-control input {
            width: 65px;
            padding: 5px 8px;   /* уменьшаем внутренние отступы (верх/низ, лево/право) */
            font-size: 14px;    /* можно уменьшить шрифт */
            height: 30px;       /* явно задать высоту */
            line-height: 1;     /* убираем лишнюю высоту строки */
        }
        .light-control {
            margin-top: 20px;
            padding: 15px;
            background: rgba(0,0,0,0.5);
            border-radius: 15px;
            line-height: 1.5;
        }
        .light-control h3 {
            margin: 0 0 10px 0;
        }
        .light-control input {
            width: 65px;
            padding: 5px 8px;   /* уменьшаем внутренние отступы (верх/низ, лево/право) */
            font-size: 14px;    /* можно уменьшить шрифт */
            height: 30px;       /* явно задать высоту */
            line-height: 1;     /* убираем лишнюю высоту строки */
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
        <div class="water-control">
            <table>
                <tr>
                    <td><h3>💧 Датчик жидкости</h3></td>
                    <td><div id="sensorStatus" class="sensor-value">Нет информации</div></td>
                </tr>
                <tr>
                    <td><h3>⛽ Управление насосом</h3></td>
                    <td><button onclick="toggleWATER()" id="waterButton" style="background-color: #4CAF50;">✅ Включить</button></td>
                </tr>
                <tr>
                    <td><h3>🌊 Расход воды</h3></td>
                    <td><span id="flowRate" style="font-size: 1.2em;">0.000</span> л/c</td>
                </tr>
                <tr>
                    <td><h3>📊 Всего воды</h3></td>
                    <td><span id="totalLiters" style="font-size: 1.2em;">0.00</span> л</td>
                </tr>
                <tr>
                    <td colspan="2">
                        <button onclick="resetTotalLiters()" style="background-color: #FF9800;">
                            🔄 Сбросить счётчик
                        </button>
                    </td>
                </tr>
                <tr>
                    <td><label>Включить автоматику:</label></td>
                    <td><input type="checkbox" id="waterAutoEnable" onchange="updateSchedule()"></td>
                </tr>
                <tr>
                    <td><label>Время включения:</label></td>
                    <td>
                        <input type="number" id="waterHour" min="0" max="23" style="width: 60px;"> :
                        <input type="number" id="waterMinute" min="0" max="59" style="width: 60px;">
                    </td>
                </tr>
                <tr>
                    <td><label>Длительность (мин):</label></td>
                    <td><input type="number" id="waterDuration" min="1" max="60" style="width: 80px;"></td>
                </tr>
            </table>
            <button onclick="saveWaterSchedule()">💾 Сохранить расписание полива</button>

            <!-- Блок статуса системы -->
            <div class="status" id="systemStatus" style="margin-top: 10px; padding: 10px; background: rgba(255,255,255,0.2); border-radius: 10px;">
                <strong>🔴 Статус системы:</strong>
                <span id="statusText">OK</span>
            </div>
        </div>  

        <!-- Все по свету -->
        <div class="light-control">
            <table>
                <tr>
                    <td><h3>💡Управление светом</h3></td>
                    <td><button onclick="toggleLIGHT()" id="lightButton" style="background-color: #4CAF50;">✅ Включить</button></td>
                </tr>
                <tr>
                    <td><label>Включить автоматику:</label></td>
                    <td><input type="checkbox" id="lightAutoEnable" onchange="saveLightSchedule()"></td>
                </tr>
                <tr>
                    <td><label>Время ВКЛЮЧЕНИЯ:</label></td>
                    <td>
                        <input type="number" id="lightOnHour" min="0" max="23" style="width: 70px;"> :
                        <input type="number" id="lightOnMinute" min="0" max="59" style="width: 70px;">
                    </td>
                </tr>
                <tr>
                    <td><label>Время ВЫКЛЮЧЕНИЯ:</label></td>
                    <td>
                        <input type="number" id="lightOffHour" min="0" max="23" style="width: 70px;"> :
                        <input type="number" id="lightOffMinute" min="0" max="59" style="width: 70px;">
                    </td>
                </tr>
            </table>
            <button onclick="saveLightSchedule()">💾 Сохранить расписание света</button>
        </div>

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

        // Функция обновления UI света
        function updateLIGHTUI(isOn) {
            const lightButton = document.getElementById('lightButton');
            
            if (isOn) {
                lightButton.innerHTML = '⛔ Выключить';
                lightButton.style.backgroundColor = '#f44336';
                lightState = true;
            } else {
                lightButton.innerHTML = '✅ Включить';
                lightButton.style.backgroundColor = '#4CAF50';
                lightState = false;
            }
        }

        // Функция переключения света
        async function toggleLIGHT() {
            try {
                // Отправляем запрос на переключение
                const response = await fetch('/light/toggle');
                const data = await response.text();
                
                if (response.ok) {
                    // Обновляем UI в зависимости от ответа сервера
                    if (data === "ON") {
                        updateLIGHTUI(true);
                        updateStatus('✅ Свет включен');
                    } else if (data === "OFF") {
                        updateLIGHTUI(false);
                        updateStatus('❌ Свет выключен');
                    }
                } else {
                    updateStatus('❌ Ошибка при управлении светом', true);
                }
            } catch (error) {
                updateStatus('❌ Ошибка соединения: ' + error.message, true);
            }
        }
        
        // Функция для получения текущего состояния света
        async function fetchLIGHTStatus() {
            try {
                const response = await fetch('/light/status');
                if (response.ok) {
                    const data = await response.text();
                    updateLIGHTUI(data === "ON");
                }
            } catch (error) {
                console.error('Ошибка получения статуса света:', error);
            }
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

        // Функция переключения насоса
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

        // ========== УПРАВЛЕНИЕ ДАТЧИКОМ РАСХОДА ==========
        // Функция получения данных о расходе воды
        async function fetchFlowData() {
            try {
                const response = await fetch('/flow/data');
                if (response.ok) {
                    const data = await response.json();
                    document.getElementById('flowRate').innerText = data.flowRate.toFixed(3);
                    document.getElementById('totalLiters').innerText = data.totalLiters.toFixed(2);
                }
            } catch (error) {
                console.error('Ошибка получения данных о расходе:', error);
            }
        }

        // Функция сброса счётчика
        async function resetTotalLiters() {
            try {
                const response = await fetch('/flow/reset');
                if (response.ok) {
                    updateStatus('✅ Счётчик воды сброшен');
                    fetchFlowData(); // Обновляем отображение
                }
            } catch (error) {
                updateStatus('❌ Ошибка сброса', true);
            }
        }

        async function fetchSystemStatus() {
            try {
                const response = await fetch('/system/status');
                const data = await response.json();
                const statusDiv = document.getElementById('statusText');
                statusDiv.innerText = data.status;
                
                // Меняем цвет в зависимости от статуса
                if (data.status.includes('СУХОЙ') || data.status.includes('АВАРИЯ')) {
                    statusDiv.style.color = '#f44336';
                } else if (data.status.includes('ВНИМАНИЕ')) {
                    statusDiv.style.color = '#FF9800';
                } else {
                    statusDiv.style.color = '#4CAF50';
                }
            } catch (error) {
                console.error('Ошибка получения статуса:', error);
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

        // ========== УПРАВЛЕНИЕ РАСПИСАНИЕМ ==========
        // Загрузка расписания с сервера
        async function loadSchedules() {
            try {
                const response = await fetch('/schedule/get');
                if (response.ok) {
                    const data = await response.json();
                    
                    // Загружаем расписание полива
                    document.getElementById('waterAutoEnable').checked = data.water.enabled;
                    document.getElementById('waterHour').value = data.water.hour;
                    document.getElementById('waterMinute').value = data.water.minute;
                    document.getElementById('waterDuration').value = data.water.duration;
                
                    // Загружаем расписание света
                    document.getElementById('lightAutoEnable').checked = data.light.enabled;
                    document.getElementById('lightOnHour').value = data.light.onHour;
                    document.getElementById('lightOnMinute').value = data.light.onMinute;
                    document.getElementById('lightOffHour').value = data.light.offHour;
                    document.getElementById('lightOffMinute').value = data.light.offMinute;
                }
            } catch (error) {
                console.error('Ошибка загрузки расписания:', error);
            }
        }

        // Сохранение расписания полива
        async function saveWaterSchedule() {
            const enabled = document.getElementById('waterAutoEnable').checked;
            const hour = parseInt(document.getElementById('waterHour').value);
            const minute = parseInt(document.getElementById('waterMinute').value);
            const duration = parseInt(document.getElementById('waterDuration').value);
            
            try {
                const response = await fetch(`/schedule/water?enabled=${enabled}&hour=${hour}&minute=${minute}&duration=${duration}`);
                if (response.ok) {
                    updateStatus('✅ Расписание полива сохранено');
                }
            } catch (error) {
                updateStatus('❌ Ошибка сохранения', true);
            }
        }

        // Сохранение расписания света
        async function saveLightSchedule() {
            const enabled = document.getElementById('lightAutoEnable').checked;
            const onHour = parseInt(document.getElementById('lightOnHour').value);
            const onMinute = parseInt(document.getElementById('lightOnMinute').value);
            const offHour = parseInt(document.getElementById('lightOffHour').value);
            const offMinute = parseInt(document.getElementById('lightOffMinute').value);
            
            try {
                const response = await fetch(`/schedule/light?enabled=${enabled}&onHour=${onHour}&onMinute=${onMinute}&offHour=${offHour}&offMinute=${offMinute}`);
                if (response.ok) {
                    updateStatus('✅ Расписание света сохранено');
                }
            } catch (error) {
                updateStatus('❌ Ошибка сохранения', true);
            }
        }

        // Обновление UI при изменении чекбокса
        function updateSchedule() {
            // Просто сохраняем при изменении
            if (document.getElementById('waterAutoEnable').checked) {
                saveWaterSchedule();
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

        // Очистка интервалов при загрузке страницы
        function startIntervals() {
            if (textInterval) clearInterval(textInterval);
            if (statusInterval) clearInterval(statusInterval);
            if (sensorInterval) clearInterval(sensorInterval);
        
            statusInterval = setInterval(fetchWATERStatus, 3000);
            sensorInterval = setInterval(fetchSensorStatus, 1000);
            timeInterval = setInterval(loadRTCTime, 1000);
            dataInterval = setInterval(loadRTCData, 1000);
            flowInterval = setInterval(fetchFlowData, 1000);
        }
    
        // Инициализация
        function init() {
            fetchLIGHTStatus();
            fetchWATERStatus();
            fetchSensorStatus();
            loadRTCTime();
            loadRTCData();
            loadSchedules();
            startIntervals();
            setTimeout(fillCurrentTime, 500);
            fetchFlowData();
            setInterval(fetchSystemStatus, 1000);
        }
    
        // Запускаем инициализацию после загрузки страницы
        init();
    </script>
</body>
</html>
)rawliteral";

// Вызов прерывания от счётчика воды
void ICACHE_RAM_ATTR pulseCounter() {
  pulseCount++;  // Увеличиваем счётчик импульсов
}

// ========== ФУНКЦИЯ РАСЧЁТА РАСХОДА ==========
void calculateFlow() {
  // Копируем значение счётчика (чтобы избежать конфликтов с прерыванием)
  unsigned long pulses;
  noInterrupts();
  pulses = pulseCount;
  pulseCount = 0;
  interrupts();

  // Расчёт расхода (л/мин)
  // Формула: (импульсы / калибровка) * 60 / время_измерения
  if (pulses > 0) {
    flowRate = pulses / flowCalibration;  // л/с
    totalLiters += flowRate;              // добавляем за 1 секунду
    Serial.printf("Импульсы: %lu, Расход: %.2f л/с, Всего: %.2f л\n", pulses, flowRate, totalLiters);
  } else {
    flowRate = 0.0;
  }

  // Serial.printf("Импульсы: %lu, Расход: %.2f л/с, Всего: %.2f л\n", pulses, flowRate, totalLiters);
}

// Проверка расхода при работе насоса
void checkDryRun() {
  static unsigned long dryRunStartTime = 0;
  static bool dryRunWarning = false;

  if (digitalRead(WATER_PIN) == HIGH) {
    if (flowRate < controlFlowRate) {
      if (!dryRunWarning) {
        dryRunStartTime = millis();
        dryRunWarning = true;
        systemStatus = "⚠️ Расхода нет!";
      }

      if (millis() - dryRunStartTime > 5000) {
        digitalWrite(WATER_PIN, LOW);
        waterAutoRunning = false;
        systemStatus = "🚨 СУХОЙ ХОД! Насос отключён";
        lastDryRunError = millis();
        dryRunWarning = false;
      }
    } else {
      if (dryRunWarning) {
        dryRunWarning = false;
        systemStatus = "OK";
      }
    }
  } else {
    dryRunWarning = false;
    if (systemStatus != "🚨 СУХОЙ ХОД! Насос отключён") {
      systemStatus = "OK";
    }
  }
}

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

  // Вывод времи в правом верхнем углу
  u8g2.setCursor(80, 12);  // Позиция: x=80, y=12
  u8g2.print(timeStr);

  // Вывод даты
  u8g2.setCursor(0, 12);
  u8g2.print(dateStr);
}


// Функция проверки расписания
void checkSchedules() {
  DateTime now = rtc.now();
  int currentHour = now.hour();
  int currentMinute = now.minute();
  int currentSecond = now.second();

  // ========== ПРОВЕРКА РАСПИСАНИЯ НАСОСА ==========
  if (waterSchedule.enabled) {
    // Проверяем время включения (с точностью до минуты)
    if (currentHour == waterSchedule.hour && currentMinute == waterSchedule.minute && currentSecond < 60 && !waterAutoRunning) {

      // Включаем насос, если есть жидкость
      if (liquidSensorState) {
        digitalWrite(WATER_PIN, HIGH);
        waterAutoRunning = true;
        waterStartTime = millis();
        Serial.println("🔄 Автополив: насос включен по расписанию");
      } else {
        Serial.println("⚠️ Автополив: нет жидкости, насос не включен");
      }
    }

    // Проверяем, нужно ли выключить насос
    if (waterAutoRunning) {
      unsigned long runTime = (millis() - waterStartTime) / 60000;  // в минутах
      if (runTime >= waterSchedule.duration) {
        digitalWrite(WATER_PIN, LOW);
        waterAutoRunning = false;
        Serial.println("🔄 Автополив: насос выключен (время истекло)");
      }
    }
  }

  // Переводим время в минуты для удобства сравнения
  int currentTotalMinutes = currentHour * 60 + currentMinute;

  // ========== ПРОВЕРКА РАСПИСАНИЯ СВЕТА ==========
  if (lightSchedule.enabled) {
    int onTotalMinutes = lightSchedule.onHour * 60 + lightSchedule.onMinute;
    int offTotalMinutes = lightSchedule.offHour * 60 + lightSchedule.offMinute;

    bool shouldBeOn = false;

    if (offTotalMinutes > onTotalMinutes) {
      // Обычный случай (например, 6:00 - 18:00)
      shouldBeOn = (currentTotalMinutes >= onTotalMinutes && currentTotalMinutes < offTotalMinutes);
    } else {
      // Переход через полночь (например, 18:00 - 6:00)
      shouldBeOn = (currentTotalMinutes >= onTotalMinutes || currentTotalMinutes < offTotalMinutes);
    }

    if (shouldBeOn && !lightAutoState) {
      digitalWrite(LIGHT_PIN, HIGH);
      lightAutoState = true;
      Serial.println("🔄 Автосвет: свет ВКЛЮЧЕН по расписанию");
    } else if (!shouldBeOn && lightAutoState) {
      digitalWrite(LIGHT_PIN, LOW);
      lightAutoState = false;
      Serial.println("🔄 Автосвет: свет ВЫКЛЮЧЕН по расписанию");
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

  // Управление 12В на свет
  pinMode(LIGHT_PIN, OUTPUT);  // Устанавливаем пин светодиода как выход
  digitalWrite(LIGHT_PIN, LOW);

  // Датчик наличия воды в баке
  pinMode(PIN_SENSOR_LIQUID, INPUT_PULLUP);  // Используем INPUT_PULLUP для стабильности
  Serial.println("Датчик жидкости настроен на D5 (GPIO14)");

  // Первое чтение датчика
  liquidSensorState = digitalRead(PIN_SENSOR_LIQUID);
  Serial.print("Начальное состояние датчика: ");
  Serial.println(liquidSensorState ? "Жидкость ЕСТЬ" : "Жидкости НЕТ");

  // ========== НАСТРОЙКА ДАТЧИКА РАСХОДА ==========
  pinMode(FLOW_SENSOR_PIN, INPUT_PULLUP);
  attachInterrupt(digitalPinToInterrupt(FLOW_SENSOR_PIN), pulseCounter, RISING);

  // Отображаем информацию на OLED
  updateOLED();

  // ========== ВЕБ-МАРШРУТЫ ==========
  // Настройка веб-маршрутов
  server.on("/", HTTP_GET, [](AsyncWebServerRequest *request) {
    request->send_P(200, "text/html", index_html);
  });

  // Маршрут для включения/выключения насоса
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

  // Маршрут для получения статуса вкл/выкл насоса
  server.on("/water/status", HTTP_GET, [](AsyncWebServerRequest *request) {
    if (digitalRead(WATER_PIN) == HIGH) {
      request->send(200, "text/plain", "ON");
    } else {
      request->send(200, "text/plain", "OFF");
    }
  });

  // Маршрут для включения/выключения света
  server.on("/light/toggle", HTTP_GET, [](AsyncWebServerRequest *request) {
    // Инвертируем состояние одной строкой
    digitalWrite(LIGHT_PIN, !digitalRead(LIGHT_PIN));

    // Отправляем ответ в зависимости от нового состояния
    if (digitalRead(LIGHT_PIN) == HIGH) {
      Serial.println("LIGHT turned ON");
      request->send(200, "text/plain", "ON");
    } else {
      Serial.println("LIGHT turned OFF");
      request->send(200, "text/plain", "OFF");
    }
  });

  // Маршрут для получения статуса вкл/выкл света
  server.on("/light/status", HTTP_GET, [](AsyncWebServerRequest *request) {
    if (digitalRead(LIGHT_PIN) == HIGH) {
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

  // ========== МАРШРУТЫ ДЛЯ ДАТЧИКА РАСХОДА ==========
  // Получение данных о расходе
  server.on("/flow/data", HTTP_GET, [](AsyncWebServerRequest *request) {
    String json = "{";
    json += "\"flowRate\":" + String(flowRate, 3) + ",";
    json += "\"totalLiters\":" + String(totalLiters, 2);
    json += "}";
    request->send(200, "application/json", json);
  });

  // Сброс счётчика
  server.on("/flow/reset", HTTP_GET, [](AsyncWebServerRequest *request) {
    totalLiters = 0;
    flowRate = 0;
    pulseCount = 0;
    request->send(200, "text/plain", "OK");
  });

  // Статус
  server.on("/system/status", HTTP_GET, [](AsyncWebServerRequest *request) {
    String json = "{";
    json += "\"status\":\"" + systemStatus + "\",";
    json += "\"errorTime\":" + String(lastDryRunError);
    json += "}";
    request->send(200, "application/json", json);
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

  // ========== МАРШРУТЫ ДЛЯ РАСПИСАНИЯ ==========
  // Получение расписания
  server.on("/schedule/get", HTTP_GET, [](AsyncWebServerRequest *request) {
    String json = "{";
    json += "\"water\":{";
    json += "\"enabled\":" + String(waterSchedule.enabled ? "true" : "false") + ",";
    json += "\"hour\":" + String(waterSchedule.hour) + ",";
    json += "\"minute\":" + String(waterSchedule.minute) + ",";
    json += "\"duration\":" + String(waterSchedule.duration);
    json += "},";
    json += "\"light\":{";
    json += "\"enabled\":" + String(lightSchedule.enabled ? "true" : "false") + ",";
    json += "\"onHour\":" + String(lightSchedule.onHour) + ",";
    json += "\"onMinute\":" + String(lightSchedule.onMinute) + ",";
    json += "\"offHour\":" + String(lightSchedule.offHour) + ",";
    json += "\"offMinute\":" + String(lightSchedule.offMinute);
    json += "}";
    json += "}";
    request->send(200, "application/json", json);
  });

  // Сохранение расписания насоса
  server.on("/schedule/water", HTTP_GET, [](AsyncWebServerRequest *request) {
    if (request->hasParam("enabled")) {
      waterSchedule.enabled = request->getParam("enabled")->value() == "true";
    }
    if (request->hasParam("hour")) {
      waterSchedule.hour = request->getParam("hour")->value().toInt();
    }
    if (request->hasParam("minute")) {
      waterSchedule.minute = request->getParam("minute")->value().toInt();
    }
    if (request->hasParam("duration")) {
      waterSchedule.duration = request->getParam("duration")->value().toInt();
    }

    Serial.printf("Расписание полива: %s в %02d:%02d на %d мин\n",
                  waterSchedule.enabled ? "ВКЛ" : "ВЫКЛ",
                  waterSchedule.hour, waterSchedule.minute, waterSchedule.duration);

    request->send(200, "text/plain", "OK");
  });

  // Сохранение расписания света
  server.on("/schedule/light", HTTP_GET, [](AsyncWebServerRequest *request) {
    if (request->hasParam("enabled")) {
      lightSchedule.enabled = request->getParam("enabled")->value() == "true";
    }
    if (request->hasParam("onHour")) {
      lightSchedule.onHour = request->getParam("onHour")->value().toInt();
    }
    if (request->hasParam("onMinute")) {
      lightSchedule.onMinute = request->getParam("onMinute")->value().toInt();
    }
    if (request->hasParam("offHour")) {
      lightSchedule.offHour = request->getParam("offHour")->value().toInt();
    }
    if (request->hasParam("offMinute")) {
      lightSchedule.offMinute = request->getParam("offMinute")->value().toInt();
    }

    Serial.printf("Расписание света: %s с %02d:%02d до %02d:%02d\n",
                  lightSchedule.enabled ? "ВКЛ" : "ВЫКЛ",
                  lightSchedule.onHour, lightSchedule.onMinute,
                  lightSchedule.offHour, lightSchedule.offMinute);

    request->send(200, "text/plain", "OK");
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

  // Читаем датчик расхода воды (раз в секунду)
  if (currentMillis - lastFlowRead >= flowReadInterval) {
    lastFlowRead = currentMillis;
    calculateFlow();
  }

  // проверка на наличие потока (чтобы насос не работал при всех закрытых клапанах)
  checkDryRun();

  // ПРОВЕРЯЕМ РАСПИСАНИЕ
  checkSchedules();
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