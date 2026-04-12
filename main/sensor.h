#pragma once

/**
 * @brief Initialize the LD2410C OUT pin (GPIO 2) as input with pull-down.
 */
void sensor_init(void);

/**
 * @brief Read current LD2410C presence state.
 * @return 1 if presence detected (GPIO HIGH), 0 if area clear (GPIO LOW).
 */
int sensor_read(void);
