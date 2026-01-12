#define F_CPU 16000000UL
#include <avr/io.h>
#include <avr/interrupt.h>
#include <util/atomic.h>
#include <stdio.h>
#include <stdbool.h> 


#define USART_TX_BUFFER_SIZE 64
#define USART_RX_BUFFER_SIZE 64

#define MICROS_PER_TIMER0_OVERFLOW (64 * 256 / (F_CPU / 1000000UL))
#define MILLIS_INC (MICROS_PER_TIMER0_OVERFLOW / 1000)
#define FRACT_INC ((MICROS_PER_TIMER0_OVERFLOW % 1000) >> 3)
#define FRACT_MAX (1000 >> 3)

#define TRIGGER_HIGH() PORTD |= (1 << 3)
#define TRIGGER_LOW()  PORTD &= ~(1 << 3)
#define ECHO           (PIND & (1 << 2))

volatile uint8_t tx_buffer[USART_TX_BUFFER_SIZE];
volatile uint8_t tx_head = 0, tx_tail = 0;
volatile uint8_t rx_buffer[USART_RX_BUFFER_SIZE];
volatile uint8_t rx_head = 0, rx_tail = 0;

ISR(USART_RX_vect) {
	uint8_t data = UDR0;
	uint8_t next = (rx_head + 1) % USART_RX_BUFFER_SIZE;
	if (next == rx_tail) return;
	rx_buffer[rx_head] = data;
	rx_head = next;
}

ISR(USART_UDRE_vect) {
	if (tx_head == tx_tail) {
		UCSR0B &= ~(1 << UDRIE0);
		return;
	}
	UDR0 = tx_buffer[tx_tail];
	tx_tail = (tx_tail + 1) % USART_TX_BUFFER_SIZE;
}

void uart_init(uint32_t baud) {
	UBRR0 = (F_CPU / 16 / baud) - 1;
	UCSR0C = (1 << UCSZ01) | (1 << UCSZ00);
	UCSR0B = (1 << RXEN0) | (1 << TXEN0) | (1 << RXCIE0);
}

void uart_tx(uint8_t data) {
	uint8_t next = (tx_head + 1) % USART_TX_BUFFER_SIZE;
	while (next == tx_tail) {}
	tx_buffer[tx_head] = data;
	tx_head = next;
	UCSR0B |= (1 << UDRIE0);
}

uint8_t uart_rx() {
	while (rx_head == rx_tail) {}
	uint8_t data = rx_buffer[rx_tail];
	rx_tail = (rx_tail + 1) % USART_RX_BUFFER_SIZE;
	return data;
}

uint8_t uart_is_available() {
	return (rx_head != rx_tail);
}

void uart_print(const char* s) {
	for (; *s; s++) {
		uart_tx(*s);
	}
}

volatile uint32_t timer0_overflow_count = 0;
volatile uint32_t timer0_millis = 0;
static uint8_t timer0_fract = 0;


ISR(TIMER0_OVF_vect) {
	uint32_t m = timer0_millis;
	uint8_t f = timer0_fract;
	m += MILLIS_INC;
	f += FRACT_INC;
	if (f >= FRACT_MAX) {
		f -= FRACT_MAX;
		m++;
	}
	timer0_fract = f;
	timer0_millis = m;
	timer0_overflow_count++;
}

void timer0_init(void) {
	cli();
	TCCR0A = 0;
	TCCR0B = (1 << CS01) | (1 << CS00);
	TIMSK0 |= (1 << TOIE0);
	timer0_overflow_count = 0;
	timer0_millis = 0;
	timer0_fract = 0;
	sei();
}

uint32_t millis(void) {
	uint32_t m;
	ATOMIC_BLOCK(ATOMIC_RESTORESTATE) {
		m = timer0_millis;
	}
	return m;
}

uint32_t micros(void) {
	uint32_t m;
	uint8_t t;
	ATOMIC_BLOCK(ATOMIC_RESTORESTATE) {
		m = timer0_overflow_count;
		t = TCNT0;
		if ((TIFR0 & (1 << TOV0)) && (t < 255)) {
			m++;
		}
	}
	return ((m << 8) + t) * (64 / (F_CPU / 1000000UL));
}


volatile bool isToneActive = false;
void tone(unsigned long frequency) {
	if (frequency == 0 || frequency > 10000) {
		tone_stop();
		return;
	}
	DDRB |= (1 << PB1);
	TCCR1A = 0;
	TCCR1B = (1 << WGM12);
	TCCR1B |= (1 << CS11);
	OCR1A = (2000000 / (2 * frequency)) - 1;
	TCCR1A |= (1 << COM1A0);
	isToneActive = true;
}
void tone_stop() {
	TCCR1A = 0;
	TCCR1B = 0;
	isToneActive = false;
}

volatile uint16_t time = 0;
volatile uint8_t time_update_flag = 0;
uint32_t start_time = 0;
volatile uint32_t last_trigger_time = 0;
const uint32_t trigger_interval = 60;


enum TriggerState { IDLE, HIGH_PULSE };
volatile enum TriggerState trigger_state = IDLE;
volatile uint32_t trigger_start_time = 0;

void us_trigger_step() {
	if (trigger_state == HIGH_PULSE && (micros() - trigger_start_time >= 10)) {
		TRIGGER_LOW();
		trigger_state = IDLE;
	}
}

void us_trigger() {
	TRIGGER_HIGH();
	trigger_state = HIGH_PULSE;
	trigger_start_time = micros();
}

ISR(INT0_vect) {
	uint32_t us = micros();
	if (ECHO) {
		start_time = us;
	}
	else {
		time = us - start_time;
		time_update_flag = 1;
	}
}

void us_init() {
	DDRD |= (1 << 3); // trigger out
	DDRD &= ~(1 << 2); // echo in
	EICRA |= (1 << ISC00);
	EICRA &= ~(1 << ISC01);
	EIMSK |= (1 << INT0);
	last_trigger_time = millis();
}

uint8_t us_check_and_trigger() {
	if (millis() - last_trigger_time >= trigger_interval) {
		last_trigger_time = millis();
		us_trigger();
		return 1;
	}
	return 0;
}

int main(void) {
	uart_init(9600);
	timer0_init();
	us_init();
	sei();

	us_trigger();
	uint32_t last_beep_time = 0;
	uint32_t sound_start = 0;
	uint8_t sound_playing = 0;

	while (1) {
		us_check_and_trigger();
		us_trigger_step();

		if (sound_playing && (millis() - sound_start >= 50)) {
			tone_stop();
			sound_playing = 0;
		}

		if (time_update_flag) {
			time_update_flag = 0;
			us_trigger();

			uint16_t d = (uint16_t)(time * (0.0343 / 2 * 278.3 / 262));

			char s[32];
			sprintf(s, "Distance: %u cm\n", d);
			uart_print(s);

			uint32_t now = millis();

			if (d < 30) {
				tone(880);
				sound_start = now;
				sound_playing = 1;
			}
			else if (d >= 30 && d < 50) {
				if (now - last_beep_time >= 200) {
					tone(440);
					sound_start = now;
					sound_playing = 1;
					last_beep_time = now;
				}
			}
			else if (d >= 50 && d < 80) {
				if (now - last_beep_time >= 500) {
					tone(440);
					sound_start = now;
					sound_playing = 1;
					last_beep_time = now;
				}
			}
			else if (d >= 80 && d < 120) {
				if (now - last_beep_time >= 1000) {
					tone(440);
					sound_start = now;
					sound_playing = 1;
					last_beep_time = now;
				}
			}
			else if (d >= 120 && d < 150) {
				if (now - last_beep_time >= 1500) {
					tone(440);
					sound_start = now;
					sound_playing = 1;
					last_beep_time = now;
				}
			}
			else {
				tone_stop();
				sound_playing = 0;
			}
		}
	}
}