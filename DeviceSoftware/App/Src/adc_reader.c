/** Manage taking ADC readings. */

#include <stdint.h>
#include <stdbool.h>

#include "stm32l4xx_hal.h"

#include "user_io.h"
#include "adc_reader.h"

// A flag to show that the conversion has completed
static volatile bool adc_complete = false;

// A flag to show that there was a conversion error
static volatile bool conv_err = false;

// DMA target - static so that a late transfer can't corrupt the stack
static uint16_t dma_buf [N_ADC_SENSORS];

// The controlling structure for ADC1
extern ADC_HandleTypeDef hadc1;

/**
 * @brief Take a set of ADC readings
 * @param timeout The time to wait for the readings, in mS
 * @param readings an array of N_ADC_SENSORS integers to put the readings into
 * @retval true if the readings were retrieved OK
 */
bool ADCTakeReadings (int timeout, uint16_t *readings) {
	static bool calibrated = false;

	if (! calibrated) {
		if (HAL_ADCEx_Calibration_Start (&hadc1, ADC_SINGLE_ENDED) != HAL_OK) {
			DebugPrint (2, true, true, "ADC calibration failed");
			return false;
		}
		calibrated = true;
	}

	adc_complete = false;
	conv_err = false;
	if (HAL_ADC_Start_DMA (&hadc1, (uint32_t *) dma_buf, N_ADC_SENSORS) != HAL_OK) {
		DebugPrint (2, true, true, "ADC failed to start");
		return false;
	}

	uint32_t start = HAL_GetTick();
	while (! adc_complete && (HAL_GetTick() - start) < (uint32_t) timeout)
		;
	HAL_ADC_Stop_DMA (&hadc1);

	if (! adc_complete || conv_err) {
		DebugPrint (2, true, true, adc_complete ? "ADC conversion error" : "Timeout waiting for ADC");
		return false;
	}

	for (int i=0; i<N_ADC_SENSORS; i++)
		readings[i] = dma_buf[i];
	DebugPrint (2, true, true, "ADC readings: %u %u %u %u",
	            readings[0], readings[1], readings[2], readings[3]);
	return true;
}

void HAL_ADC_ConvCpltCallback(ADC_HandleTypeDef *hadc) {
	if (hadc->Instance == ADC1) {
		adc_complete = true;
	}
}

void HAL_ADC_ErrorCallback(ADC_HandleTypeDef *hadc) {
    if (hadc->Instance == ADC1) {
		conv_err = true;
		adc_complete = true;
    }
}
