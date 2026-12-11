# Smart Water Monitoring System

ESP32 + FreeRTOS pump monitoring system that detects overcurrent, overheating, dry running and low flow with priority-based fault handling, simulated in Wokwi.

Developed as a PBL project for **Advanced Embedded Systems (AES)**, Semester VII, Department of ECE, St Joseph Engineering College, Mangaluru. 🏆 Secured **2nd place**.

## Overview

Pumps get damaged by dry running, low flow, overheating and overcurrent, yet these problems are usually noticed late. In our survey of 49 respondents, only 18.4% said they identify pump problems before performance is affected.

This project monitors four parameters, detects four faults, assigns each a priority, and shows the pump status through LEDs and the Serial Monitor.

## Features

- Monitors water level, flow, temperature and current
- Threshold-based detection of four faults with priorities 1 to 4
- Separate monitoring and fault-handling FreeRTOS tasks
- Simulated pump shutdown for critical faults; warning only for low flow
- LED indication and detailed Serial Monitor output

## RTOS Concepts Used

- 2 tasks (MonitoringTask, FaultTask)
- 1 queue (single slot, `xQueueOverwrite`, holds the latest status)
- 2 binary semaphores (monitor trigger, fault event)
- 1 mutex (protects Serial Monitor output)
- 1 auto-reload software timer (500 ms)
- Dynamic task priority change using `vTaskPrioritySet()`

## How It Works

1. The software timer triggers a monitoring cycle every 500 ms.
2. The monitoring task reads the four ADC inputs and checks them in this order: current, temperature, water level, flow.
3. The first matching fault is selected and sent through the queue.
4. The fault task updates the LEDs and prints the condition, priority and pump status.

Only one fault is reported per cycle.

## Pin Configuration

| Component | ESP32 Pin | Function |
|---|---|---|
| Potentiometer 1 | GPIO 34 | Water level |
| Potentiometer 2 | GPIO 35 | Flow |
| Potentiometer 3 | GPIO 32 | Temperature |
| Potentiometer 4 | GPIO 33 | Current |
| LED 1 | GPIO 25 | Pump status |
| LED 2 | GPIO 26 | Fault indicator |
| LED 3 | GPIO 27 | Low-flow warning |

## Fault Detection

Thresholds are raw 12-bit ADC counts.

| Fault | Condition | Priority | Pump status |
|---|---|---|---|
| Overcurrent | Current ≥ 2800 | 4 | Simulated shutdown |
| Overheating | Temperature ≥ 2800 | 3 | Simulated shutdown |
| Dry running | Water ≤ 1200 | 2 | Simulated shutdown |
| Low flow | Flow ≤ 1200 | 1 | Running, warning |
| Normal | None of the above | 0 | Running |

## Simulation Results

All 8 test cases in Wokwi gave the expected fault.

| No. | Test case | Water | Flow | Temp. | Current | Detected (priority) |
|---|---|---|---|---|---|---|
| 1 | Overcurrent | 0 | 0 | 0 | 3246 | OVERCURRENT (4) |
| 2 | Overheating | 0 | 0 | 2958 | 32 | OVERHEATING (3) |
| 3 | Dry running | 0 | 0 | 0 | 32 | DRY RUNNING (2) |
| 4 | Low flow | 3382 | 0 | 0 | 32 | LOW FLOW (1) |
| 5 | Low flow (water 2110) | 2110 | 0 | 0 | 0 | LOW FLOW (1) |
| 6 | Overheating + dry running | 320 | 3975 | 3959 | 0 | OVERHEATING (3) |
| 7 | Normal operation | 3050 | 3230 | 2774 | 1197 |
