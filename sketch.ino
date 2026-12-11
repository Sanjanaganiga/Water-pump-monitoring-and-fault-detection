#include <Arduino.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/queue.h"
#include "freertos/semphr.h"
#include "freertos/timers.h"

// ---------- PIN CONFIGURATION ----------
#define WATER_PIN 34
#define FLOW_PIN 35
#define TEMP_PIN 32
#define CURRENT_PIN 33
#define PUMP_LED 25
#define FAULT_LED 26
#define WARNING_LED 27

// ---------- THRESHOLDS ----------
#define WATER_LOW 1200
#define FLOW_LOW 1200
#define TEMP_HIGH 2800
#define CURRENT_HIGH 2800

// ---------- TASK PRIORITIES ----------
#define MONITOR_PRIORITY 2
#define FAULT_TASK_PRIORITY 3
#define CRITICAL_MONITOR_PRIORITY 4

// ---------- FAULT TYPES ----------
enum FaultType {
  NORMAL,
  LOW_FLOW,
  DRY_RUNNING,
  OVERHEATING,
  OVERCURRENT
};

// ---------- SENSOR DATA ----------
struct SensorData {
  int water;
  int flow;
  int temperature;
  int current;
};

// ---------- QUEUE MESSAGE ----------
struct FaultMessage {
  SensorData sensors;
  FaultType fault;
  int faultPriority;
};

// ---------- RTOS HANDLES ----------
QueueHandle_t faultQueue;
SemaphoreHandle_t serialMutex;
SemaphoreHandle_t monitorTriggerSemaphore;
SemaphoreHandle_t faultEventSemaphore;
TimerHandle_t monitorTimer;
TaskHandle_t monitoringTaskHandle = NULL;
TaskHandle_t faultTaskHandle = NULL;

// ---------- FUNCTION DECLARATIONS ----------
SensorData readSensors();
FaultType detectFault(const SensorData &data);
int getFaultPriority(FaultType fault);
const char* getFaultName(FaultType fault);
void monitoringTask(void *parameter);
void faultTask(void *parameter);
void timerCallback(TimerHandle_t timer);

// ---------- READ SIMULATED SENSORS ----------
SensorData readSensors() {
  SensorData data;

  data.water = analogRead(WATER_PIN);
  data.flow = analogRead(FLOW_PIN);
  data.temperature = analogRead(TEMP_PIN);
  data.current = analogRead(CURRENT_PIN);

  return data;
}

// ---------- DETECT HIGHEST-PRIORITY FAULT ----------
FaultType detectFault(const SensorData &data) {

  // Highest priority: overcurrent
  if (data.current >= CURRENT_HIGH) {
    return OVERCURRENT;
  }
  // Next priority: overheating
  if (data.temperature >= TEMP_HIGH) {
    return OVERHEATING;
  }
  // Low water indicates possible dry running
  if (data.water <= WATER_LOW) {
    return DRY_RUNNING;
  }
  // Low flow warning
  if (data.flow <= FLOW_LOW) {
    return LOW_FLOW;
  }
  return NORMAL;
}

// ---------- FAULT PRIORITY ----------
int getFaultPriority(FaultType fault) {
  switch (fault) {
    case OVERCURRENT:  return 4;
    case OVERHEATING:  return 3;
    case DRY_RUNNING:  return 2;
    case LOW_FLOW:     return 1;
    default:           return 0;
  }
}

// ---------- FAULT NAME ----------
const char* getFaultName(FaultType fault) {
  switch (fault) {
    case OVERCURRENT: return "OVERCURRENT";
    case OVERHEATING: return "OVERHEATING";
    case DRY_RUNNING: return "DRY RUNNING";
    case LOW_FLOW:    return "LOW FLOW";
    default:          return "NORMAL";
  }
}

// ---------- SOFTWARE TIMER CALLBACK ----------
void timerCallback(TimerHandle_t timer) {

  // Signal the monitoring task every 500 ms.
  // This callback does not read sensors or print messages.
  xSemaphoreGive(monitorTriggerSemaphore);
}

// ---------- MONITORING TASK ----------
void monitoringTask(void *parameter) {

  while (true) {

    // Wait until the software timer signals a new reading.
    xSemaphoreTake(monitorTriggerSemaphore, portMAX_DELAY);
    SensorData data = readSensors();
    FaultType detectedFault = detectFault(data);
    FaultMessage message;
    message.sensors = data;
    message.fault = detectedFault;
    message.faultPriority = getFaultPriority(detectedFault);

    // Demonstrate dynamic task-priority changes.
    // Critical faults temporarily raise this task's priority.
    if (detectedFault == OVERCURRENT ||
        detectedFault == OVERHEATING ||
        detectedFault == DRY_RUNNING) {

      vTaskPrioritySet(NULL, CRITICAL_MONITOR_PRIORITY);

    } else {
      vTaskPrioritySet(NULL, MONITOR_PRIORITY);
    }

    // A queue of length one keeps the most recent status.
    xQueueOverwrite(faultQueue, &message);

    // Notify the fault-handling task that new data is available.
    xSemaphoreGive(faultEventSemaphore);

    // Protect shared Serial Monitor output with a mutex.
    if (xSemaphoreTake(serialMutex, portMAX_DELAY) == pdTRUE) {

      Serial.println("\n--- Sensor Readings ---");
      Serial.print("Water: ");
      Serial.println(data.water);

      Serial.print("Flow: ");
      Serial.println(data.flow);

      Serial.print("Temperature: ");
      Serial.println(data.temperature);

      Serial.print("Current: ");
      Serial.println(data.current);

      xSemaphoreGive(serialMutex);
    }
  }
}

// ---------- FAULT-HANDLING TASK ----------
void faultTask(void *parameter) {
  FaultMessage message;
  while (true) {
    // Wait for a new fault/status notification.
    xSemaphoreTake(faultEventSemaphore, portMAX_DELAY);

    // Retrieve the latest queued message.
    if (xQueueReceive(faultQueue, &message, 0) == pdTRUE) {

      bool anyFault = (message.fault != NORMAL);
      bool pumpShutdown =
          (message.fault == DRY_RUNNING ||
           message.fault == OVERHEATING ||
           message.fault == OVERCURRENT);

      // Update simulated pump and warning LEDs.
      digitalWrite(PUMP_LED, pumpShutdown ? LOW : HIGH);
      digitalWrite(FAULT_LED, anyFault ? HIGH : LOW);
      digitalWrite(WARNING_LED,
                   message.fault == LOW_FLOW ? HIGH : LOW);

      // Protect Serial Monitor output with the same mutex.
      if (xSemaphoreTake(serialMutex, portMAX_DELAY) == pdTRUE) {
        Serial.println("--- System Status ---");
        Serial.print("Detected condition: ");
        Serial.println(getFaultName(message.fault));
        Serial.print("Fault priority: ");
        Serial.println(message.faultPriority);

        if (pumpShutdown) {
          Serial.println(
              "Pump status: SIMULATED SHUTDOWN");
        } else if (message.fault == LOW_FLOW) {
          Serial.println(
              "Pump status: RUNNING - LOW FLOW WARNING");
        } else {
          Serial.println(
              "Pump status: RUNNING - NORMAL");
        }

        Serial.println("---------------------");
        xSemaphoreGive(serialMutex);
      }
    }
  }
}

// ---------- SETUP ----------
void setup() {

  Serial.begin(115200);
  analogReadResolution(12);
  pinMode(PUMP_LED, OUTPUT);
  pinMode(FAULT_LED, OUTPUT);
  pinMode(WARNING_LED, OUTPUT);
  digitalWrite(PUMP_LED, HIGH);
  digitalWrite(FAULT_LED, LOW);
  digitalWrite(WARNING_LED, LOW);

  // Create a queue with one message slot.
  faultQueue = xQueueCreate(1, sizeof(FaultMessage));

  // Create a mutex to protect shared Serial output.
  serialMutex = xSemaphoreCreateMutex();

  // Create binary semaphores for task signalling.
  monitorTriggerSemaphore = xSemaphoreCreateBinary();
  faultEventSemaphore = xSemaphoreCreateBinary();

  if (faultQueue == NULL ||
      serialMutex == NULL ||
      monitorTriggerSemaphore == NULL ||
      faultEventSemaphore == NULL) {

    Serial.println("RTOS resource creation failed!");

    while (true) {
      delay(1000);
    }
  }

  // Create the monitoring task.
  xTaskCreate(
      monitoringTask,
      "MonitoringTask",
      4096,
      NULL,
      MONITOR_PRIORITY,
      &monitoringTaskHandle
  );

  // Create the fault-handling task.
  xTaskCreate(
      faultTask,
      "FaultTask",
      4096,
      NULL,
      FAULT_TASK_PRIORITY,
      &faultTaskHandle
  );

  // Create an auto-reloading software timer.
  monitorTimer = xTimerCreate(
      "MonitorTimer",
      pdMS_TO_TICKS(500),
      pdTRUE,
      NULL,
      timerCallback
  );

  if (monitorTimer == NULL) {
    Serial.println("Software timer creation failed!");

    while (true) {
      delay(1000);
    }
  }

  // Start the timer.
  if (xTimerStart(monitorTimer, 0) != pdPASS) {
    Serial.println("Software timer failed to start!");

    while (true) {
      delay(1000);
    }
  }

  Serial.println("Smart Water Monitoring System Started");
}

// ---------- MAIN LOOP ----------
void loop() {

  // FreeRTOS tasks handle the application.
  // The Arduino loop does not perform monitoring.
  vTaskDelay(pdMS_TO_TICKS(1000));
}
