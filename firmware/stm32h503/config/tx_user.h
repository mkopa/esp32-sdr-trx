/*
 * ThreadX configuration for this firmware (included through TX_INCLUDE_USER_DEFINE_FILE).
 * 1 ms ticks: the audio feeder runs once per USB frame.
 */
#ifndef IQSTREAM_STM32H503_TX_USER_H
#define IQSTREAM_STM32H503_TX_USER_H

/* The H503 has no secure world in this firmware: same as the ST example (.cproject). */
#define TX_SINGLE_MODE_NON_SECURE

#define TX_TIMER_TICKS_PER_SECOND 1000UL

#endif
