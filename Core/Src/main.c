/* USER CODE BEGIN Header */
/**
  ******************************************************************************
  * @file           : main.c
  * @brief          : Main program body
  ******************************************************************************
  * @attention
  *
  * Copyright (c) 2025 STMicroelectronics.
  * All rights reserved.
  *
  * This software is licensed under terms that can be found in the LICENSE file
  * in the root directory of this software component.
  * If no LICENSE file comes with this software, it is provided AS-IS.
  *
  ******************************************************************************
  */
/* USER CODE END Header */
/* Includes ------------------------------------------------------------------*/
#include "main.h"
#include "adc.h"
#include "i2c.h"
#include "iwdg.h"
#include "usart.h"
#include "gpio.h"

/* Private includes ----------------------------------------------------------*/
/* USER CODE BEGIN Includes */
#include "flex_sensor.h"
#include "touch_sensor.h"
#include <stdio.h>
#include <string.h>
/* USER CODE END Includes */

/* Private typedef -----------------------------------------------------------*/
/* USER CODE BEGIN PTD */

/* USER CODE END PTD */

/* Private define ------------------------------------------------------------*/
/* USER CODE BEGIN PD */
// MPU6050 I2C Address
#define MPU6050_ADDR 0x68 << 1 // Shifted left for STM32 HAL

// MPU6050 Register Addresses
#define ACCEL_XOUT_H 0x3B

// Sensitivity values (based on configuration)
#define ACCEL_SENSITIVITY 16384.0 // For ±2g
#define GYRO_SENSITIVITY 131.0    // For ±250°/s
#define PWR_MGMT_1 0x6B

/* USER CODE END PD */

/* Private macro -------------------------------------------------------------*/
/* USER CODE BEGIN PM */

/* USER CODE END PM */

/* Private variables ---------------------------------------------------------*/

/* USER CODE BEGIN PV */
// Variables for raw data
int16_t accel_x_raw, accel_y_raw, accel_z_raw;
int16_t gyro_x_raw, gyro_y_raw, gyro_z_raw;
int16_t accelGyroSensors[16][6]; // Buffer for 16 readings
int16_t sensorsFiltered[6];      // Averaged sensor values
uint8_t packet[30];              // Data packet
uint8_t rawData[14];
uint8_t check;
uint16_t flexAveraged[5];
uint16_t averagedTouch[2];

// Variables for converted (real-world) data
float accel_x_g, accel_y_g, accel_z_g;
float gyro_x_dps, gyro_y_dps, gyro_z_dps;

/* USER CODE END PV */

/* Private function prototypes -----------------------------------------------*/
void SystemClock_Config(void);
/* USER CODE BEGIN PFP */

/* USER CODE END PFP */

/* Private user code ---------------------------------------------------------*/
/* USER CODE BEGIN 0 */
// Function to wake up MPU6050
void WakeUpMPU6050() {
    uint8_t data = 0x00; // 0x00 to wake up the sensor
    HAL_I2C_Mem_Write(&hi2c1, MPU6050_ADDR, PWR_MGMT_1, 1, &data, 1, HAL_MAX_DELAY);
}

// Function to initialize MPU6050
void MPU6050_Init(void) {
    uint8_t data;

    // Check MPU6050 WHO_AM_I Register
    HAL_I2C_Mem_Read(&hi2c1, MPU6050_ADDR, 0x75, 1, &check, 1, HAL_MAX_DELAY);
    if (check == 0x68) {  // Check if the response is correct
        // Wake up the sensor by writing 0 to the power management register
        data = 0x00;
        HAL_I2C_Mem_Write(&hi2c1, MPU6050_ADDR, 0x6B, 1, &data, 1, HAL_MAX_DELAY);

        // Configure accelerometer range to ±2g (default)
        data = 0x00;
        HAL_I2C_Mem_Write(&hi2c1, MPU6050_ADDR, 0x1C, 1, &data, 1, HAL_MAX_DELAY);

        // Configure gyroscope range to ±250°/s (default)
        data = 0x00;
        HAL_I2C_Mem_Write(&hi2c1, MPU6050_ADDR, 0x1B, 1, &data, 1, HAL_MAX_DELAY);
    }
}

// Function to read raw accelerometer and gyroscope data
void MPU6050_ReadAccelGyro() {
    // Read 14 bytes starting from ACCEL_XOUT_H
    HAL_I2C_Mem_Read(&hi2c1, MPU6050_ADDR, ACCEL_XOUT_H, 1, rawData, 14, HAL_MAX_DELAY);

    // Combine high and low bytes for accelerometer
    accel_x_raw = (int16_t)(rawData[0] << 8 | rawData[1]);
    accel_y_raw = (int16_t)(rawData[2] << 8 | rawData[3]);
    accel_z_raw = (int16_t)(rawData[4] << 8 | rawData[5]);

    // Combine high and low bytes for gyroscope
    gyro_x_raw = (int16_t)(rawData[8] << 8 | rawData[9]);
    gyro_y_raw = (int16_t)(rawData[10] << 8 | rawData[11]);
    gyro_z_raw = (int16_t)(rawData[12] << 8 | rawData[13]);
}

// Function to convert raw data to real-world units
void ConvertToRealUnits() {
    // Convert accelerometer data to g (gravity)
    accel_x_g = accel_x_raw / ACCEL_SENSITIVITY;
    accel_y_g = accel_y_raw / ACCEL_SENSITIVITY;
    accel_z_g = accel_z_raw / ACCEL_SENSITIVITY;

    // Convert gyroscope data to degrees per second (dps)
    gyro_x_dps = gyro_x_raw / GYRO_SENSITIVITY;
    gyro_y_dps = gyro_y_raw / GYRO_SENSITIVITY;
    gyro_z_dps = gyro_z_raw / GYRO_SENSITIVITY;
}

// Function to average 16 samples
void Average_Sensor_Data(void) {
    memset(sensorsFiltered, 0, sizeof(sensorsFiltered));
    for (int i = 0; i < 6; i++) {
        for (int j = 0; j < 16; j++) {
            sensorsFiltered[i] += accelGyroSensors[j][i] >> 8;
        }
    }
}

// Function to prepare the data packet
void Prepare_Packet(void) {
    // Add header bytes
    packet[0] = 0xA1;
    packet[1] = 0xB2;
    packet[2] = 0xC3;
    packet[3] = 0xD4;

    // Add IMU data
    for (int i = 0; i < 6; i++) {
        packet[4 + i * 2] = sensorsFiltered[i] & 0xFF;          // Lower byte
        packet[5 + i * 2] = (sensorsFiltered[i] >> 8) & 0xFF;  // Upper byte
    }

    // Add Flex sensor data
    for (int i = 0; i < 5; i++) {
        packet[16 + i * 2] = flexAveraged[i] & 0xFF;          // Lower byte
        packet[17 + i * 2] = (flexAveraged[i] >> 8) & 0xFF;  // Upper byte
    }

    // Add Touch sensor data
    packet[26] = averagedTouch[0];  // Touch sensor 1
    packet[27] = averagedTouch[1];  // Touch sensor 2

    // Compute checksum
    uint16_t checksum = 0;
    for (int i = 4; i < 28; i++) {
        checksum += packet[i];
    }
    packet[28] = checksum & 0xFF;          // Lower byte of checksum
    packet[29] = (checksum >> 8) & 0xFF;   // Upper byte of checksum
}

// Debugging: Print the packet in hexadecimal format
void Debug_Print_Packet(uint8_t *packet, size_t size) {
    char debugBuffer[100];
    for (size_t i = 0; i < size; i++) {
        sprintf(debugBuffer, "%02X ", packet[i]); // Convert each byte to hexadecimal
        HAL_UART_Transmit(&huart1, (uint8_t *)debugBuffer, strlen(debugBuffer), HAL_MAX_DELAY);
    }
    HAL_UART_Transmit(&huart1, (uint8_t *)"\r\n", 2, HAL_MAX_DELAY); // New line
}
/* USER CODE END 0 */

/**
  * @brief  The application entry point.
  * @retval int
  */
int main(void)
{

  /* USER CODE BEGIN 1 */

  /* USER CODE END 1 */

  /* MCU Configuration--------------------------------------------------------*/

  /* Reset of all peripherals, Initializes the Flash interface and the Systick. */
  HAL_Init();

  /* USER CODE BEGIN Init */

  /* USER CODE END Init */

  /* Configure the system clock */
  SystemClock_Config();

  /* USER CODE BEGIN SysInit */

  /* USER CODE END SysInit */

  /* Initialize all configured peripherals */
  MX_GPIO_Init();
  MX_I2C1_Init();
  MX_USART1_UART_Init();
  MX_IWDG_Init();
  MX_ADC1_Init();
  /* USER CODE BEGIN 2 */
  // Initialize MPU6050
  WakeUpMPU6050();
  MPU6050_Init();
  /* USER CODE END 2 */

  /* Infinite loop */
  /* USER CODE BEGIN WHILE */
  while (1)
  {

	  // Collect 16 readings
	         for (int i = 0; i < 16; i++) {
	             MPU6050_ReadAccelGyro();
	             accelGyroSensors[i][0] = accel_x_raw;
	             accelGyroSensors[i][1] = accel_y_raw;
	             accelGyroSensors[i][2] = accel_z_raw;
	             accelGyroSensors[i][3] = gyro_x_raw;
	             accelGyroSensors[i][4] = gyro_y_raw;
	             accelGyroSensors[i][5] = gyro_z_raw;
	             HAL_Delay(2); // Small delay between readings
	         }

	         // Average the data
	         Average_Sensor_Data();
	         Read_Flex_Sensors(flexAveraged);
	         Read_Touch_Sensors(averagedTouch);

	         // Prepare the packet
	         Prepare_Packet();
	         // Debug: Print packet content in hexadecimal format
	        // Debug_Print_Packet(packet, sizeof(packet));

	         // Transmit the packet via UART
	         HAL_UART_Transmit(&huart1, packet, sizeof(packet), HAL_MAX_DELAY);

	         // Debugging: Display averaged sensor data
	         char displayBuffer[128];
	         sprintf(displayBuffer,
	                 "Accel: X=%d, Y=%d, Z=%d | Gyro: X=%d, Y=%d, Z=%d\r\n",
	                 sensorsFiltered[0], sensorsFiltered[1], sensorsFiltered[2],
	                 sensorsFiltered[3], sensorsFiltered[4], sensorsFiltered[5]);
	         //HAL_UART_Transmit(&huart1, (uint8_t *)displayBuffer, strlen(displayBuffer), HAL_MAX_DELAY);
	         // Print flex sensor data to UART
	         char uartBuffer[50];
	         for (int i = 0; i < 5; i++) {
	             sprintf(uartBuffer, "Sensor %d Value = %5.2f V\r\n", i + 1, (float)flexAveraged[i] * 3.3 / 4096);
	            // HAL_UART_Transmit(&huart1, (uint8_t *)uartBuffer, strlen(uartBuffer), 100);
	         }
	   	    // Debug message
	   	    char message[50];
	   	    sprintf(message, "Avg Touch1: %d, Touch2: %d\r\n", averagedTouch[0], averagedTouch[1]);
	   	    //HAL_UART_Transmit(&huart1, (uint8_t *)message, strlen(message), HAL_MAX_DELAY);
	         // Refresh the watchdog timer
	         HAL_IWDG_Refresh(&hiwdg);

	         // Delay to maintain a loop timing
	         HAL_Delay(100);


    /* USER CODE END WHILE */

    /* USER CODE BEGIN 3 */
  }
  /* USER CODE END 3 */
}

/**
  * @brief System Clock Configuration
  * @retval None
  */
void SystemClock_Config(void)
{
  RCC_OscInitTypeDef RCC_OscInitStruct = {0};
  RCC_ClkInitTypeDef RCC_ClkInitStruct = {0};
  RCC_PeriphCLKInitTypeDef PeriphClkInit = {0};

  /** Initializes the RCC Oscillators according to the specified parameters
  * in the RCC_OscInitTypeDef structure.
  */
  RCC_OscInitStruct.OscillatorType = RCC_OSCILLATORTYPE_LSI|RCC_OSCILLATORTYPE_HSE;
  RCC_OscInitStruct.HSEState = RCC_HSE_ON;
  RCC_OscInitStruct.HSEPredivValue = RCC_HSE_PREDIV_DIV1;
  RCC_OscInitStruct.HSIState = RCC_HSI_ON;
  RCC_OscInitStruct.LSIState = RCC_LSI_ON;
  RCC_OscInitStruct.PLL.PLLState = RCC_PLL_ON;
  RCC_OscInitStruct.PLL.PLLSource = RCC_PLLSOURCE_HSE;
  RCC_OscInitStruct.PLL.PLLMUL = RCC_PLL_MUL9;
  if (HAL_RCC_OscConfig(&RCC_OscInitStruct) != HAL_OK)
  {
    Error_Handler();
  }

  /** Initializes the CPU, AHB and APB buses clocks
  */
  RCC_ClkInitStruct.ClockType = RCC_CLOCKTYPE_HCLK|RCC_CLOCKTYPE_SYSCLK
                              |RCC_CLOCKTYPE_PCLK1|RCC_CLOCKTYPE_PCLK2;
  RCC_ClkInitStruct.SYSCLKSource = RCC_SYSCLKSOURCE_PLLCLK;
  RCC_ClkInitStruct.AHBCLKDivider = RCC_SYSCLK_DIV1;
  RCC_ClkInitStruct.APB1CLKDivider = RCC_HCLK_DIV2;
  RCC_ClkInitStruct.APB2CLKDivider = RCC_HCLK_DIV1;

  if (HAL_RCC_ClockConfig(&RCC_ClkInitStruct, FLASH_LATENCY_2) != HAL_OK)
  {
    Error_Handler();
  }
  PeriphClkInit.PeriphClockSelection = RCC_PERIPHCLK_ADC;
  PeriphClkInit.AdcClockSelection = RCC_ADCPCLK2_DIV6;
  if (HAL_RCCEx_PeriphCLKConfig(&PeriphClkInit) != HAL_OK)
  {
    Error_Handler();
  }
}

/* USER CODE BEGIN 4 */

/* USER CODE END 4 */

/**
  * @brief  This function is executed in case of error occurrence.
  * @retval None
  */
void Error_Handler(void)
{
  /* USER CODE BEGIN Error_Handler_Debug */
  /* User can add his own implementation to report the HAL error return state */
  __disable_irq();
  while (1)
  {
  }
  /* USER CODE END Error_Handler_Debug */
}

#ifdef  USE_FULL_ASSERT
/**
  * @brief  Reports the name of the source file and the source line number
  *         where the assert_param error has occurred.
  * @param  file: pointer to the source file name
  * @param  line: assert_param error line source number
  * @retval None
  */
void assert_failed(uint8_t *file, uint32_t line)
{
  /* USER CODE BEGIN 6 */
  /* User can add his own implementation to report the file name and line number,
     ex: printf("Wrong parameters value: file %s on line %d\r\n", file, line) */
  /* USER CODE END 6 */
}
#endif /* USE_FULL_ASSERT */
