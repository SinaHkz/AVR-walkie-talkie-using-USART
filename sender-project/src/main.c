/*
 * Link Messenger — STANDBY SENDER (ATmega16/32 @ 8 MHz)
 * LCD: D0..D7 -> PORTC, RS/RW/EN -> PA0/PA1/PA2
 * LED (common anode): Red PB3, Green PB4 (HIGH=OFF, LOW=ON)
 * Keys: H->PD2(INT0), O->PD3(INT1), R->PB2(INT2)
 * Pot: ADC3 (PA3)
 * UART: PD0(RX), PD1(TX), 8N1
 */

#define F_CPU 8000000UL
#include <avr/io.h>
#include <util/delay.h>
#include <avr/interrupt.h>
#include <avr/sleep.h>
#include <stdint.h>

#define SYNC_CODE 0xAA
#define STANDBY_BAUD 34800UL
#define STANDBY_CHAR 's'

/* ------------------ LCD ------------------ */
#define LCD_DATA_PORT PORTC
#define LCD_DATA_DDR DDRC
#define LCD_CTRL_PORT PORTA
#define LCD_CTRL_DDR DDRA
#define LCD_RS PA0
#define LCD_RW PA1
#define LCD_EN PA2
static inline void lcd_en_pulse(void)
{
    LCD_CTRL_PORT |= (1 << LCD_EN);
    _delay_us(1);
    LCD_CTRL_PORT &= ~(1 << LCD_EN);
}
static inline void LCD_cmd(uint8_t c)
{
    LCD_DATA_PORT = c;
    LCD_CTRL_PORT &= ~((1 << LCD_RS) | (1 << LCD_RW));
    lcd_en_pulse();
    _delay_ms(2);
}
static inline void LCD_write(uint8_t d)
{
    LCD_DATA_PORT = d;
    LCD_CTRL_PORT &= ~(1 << LCD_RW);
    LCD_CTRL_PORT |= (1 << LCD_RS);
    lcd_en_pulse();
    _delay_ms(2);
}
static inline void LCD_init(void)
{
    LCD_DATA_DDR = 0xFF;
    LCD_CTRL_DDR |= (1 << LCD_RS) | (1 << LCD_RW) | (1 << LCD_EN);
    _delay_ms(20);
    LCD_cmd(0x38);
    LCD_cmd(0x01);
    LCD_cmd(0x0C);
    LCD_cmd(0x80);
}
static inline void display_text(const char *s)
{
    LCD_cmd(0x01);
    for (uint8_t i = 0; s[i]; ++i)
        LCD_write((uint8_t)s[i]);
}

/* ------------------ LED ------------------ */
static inline void LED_setup(void)
{
    DDRB |= (1 << PB3) | (1 << PB4);
    PORTB |= (1 << PB3) | (1 << PB4);
}
static inline void LED_Off(void) { PORTB |= (1 << PB3) | (1 << PB4); }
static inline void LED_Red(void)
{
    PORTB &= ~(1 << PB3);
    PORTB |= (1 << PB4);
}
static inline void LED_Green(void)
{
    PORTB &= ~(1 << PB4);
    PORTB |= (1 << PB3);
}

/* ------------------ ADC (pot on ADC3) ------------------ */
static inline void ADC_init(void)
{
    ADMUX = (1 << REFS0);
    ADCSRA = (1 << ADEN) | (1 << ADPS2) | (1 << ADPS1);
}
static inline uint16_t ADC_read(uint8_t ch)
{
    ch &= 0x07;
    ADMUX = (ADMUX & 0xF8) | ch;
    ADCSRA |= (1 << ADSC);
    while (ADCSRA & (1 << ADSC))
        ;
    return ADC;
}
static inline unsigned long select_baud(void)
{
    uint16_t pot = ADC_read(3);
    uint8_t pct = (uint32_t)pot * 100UL / 1023UL;
    if (pct <= 25)
        return 4800UL;
    else if (pct <= 50)
        return 9600UL;
    else if (pct <= 75)
        return 19200UL;
    else
        return 115200UL;
}

/* ------------------ UART (auto U2X for best error) ------------------ */
static inline void USART_init_baud(unsigned long baud)
{
    uint32_t dn = 16UL * baud, dx = 8UL * baud;
    uint32_t ubrr_n = (F_CPU + dn / 2) / dn - 1, ubrr_x = (F_CPU + dx / 2) / dx - 1;
    if (ubrr_n > 4095)
        ubrr_n = 4095;
    if (ubrr_x > 4095)
        ubrr_x = 4095;
    uint32_t act_n = F_CPU / (16UL * (ubrr_n + 1)), act_x = F_CPU / (8UL * (ubrr_x + 1));
    uint32_t err_n = (act_n > baud ? act_n - baud : baud - act_n), err_x = (act_x > baud ? act_x - baud : baud - act_x);
    uint8_t use_x = (err_x <= err_n);
    if (use_x)
        UCSRA |= (1 << U2X);
    else
        UCSRA &= ~(1 << U2X);
    UBRRH = ((use_x ? ubrr_x : ubrr_n) >> 8);
    UBRRL = (uint8_t)(use_x ? ubrr_x : ubrr_n);
    UCSRB = (1 << RXEN) | (1 << TXEN) | (1 << RXCIE);
    UCSRC = (1 << URSEL) | (1 << UCSZ1) | (1 << UCSZ0); // 8N1
}
static inline void USART_tx(uint8_t d)
{
    while (!(UCSRA & (1 << UDRE)))
        ;
    UDR = d;
}
static inline uint8_t usart_has_byte(void) { return (UCSRA & (1 << RXC)); }
static inline uint8_t USART_rx(void) { return UDR; }
static inline void uart_flush(void)
{
    while (UCSRA & (1 << RXC))
        (void)UDR;
}

/* ------------------ Buttons ------------------ */
static inline void IO_buttons_init(void)
{
    DDRD &= ~((1 << PD2) | (1 << PD3));
    DDRB &= ~(1 << PB2);
    PORTD |= (1 << PD2) | (1 << PD3);
    PORTB |= (1 << PB2);
    MCUCR |= (1 << ISC01) | (1 << ISC11);
    MCUCSR &= ~(1 << ISC2);
    GICR |= (1 << INT0) | (1 << INT1) | (1 << INT2);
}
static inline uint8_t btn_pressed(volatile uint8_t *pin, uint8_t bit)
{
    if (!(*pin & (1 << bit)))
    {
        _delay_ms(25);
        if (!(*pin & (1 << bit)))
        {
            while (!(*pin & (1 << bit)))
                ;
            _delay_ms(10);
            return 1;
        }
    }
    return 0;
}

/* ------------------ Timer1: 1 Hz + scheduler ------------------ */
volatile uint8_t standby_active = 0, standby_start_flag = 0, standby_done_flag = 0;
static volatile uint8_t s60 = 0, s2 = 0;
static inline void reset_60s_counter(void)
{
    uint8_t sreg = SREG;
    cli();
    s60 = 0;
    SREG = sreg;
}

ISR(TIMER1_COMPA_vect)
{
    if (standby_active)
    {
        if (++s2 >= 1)
        {
            s2 = 0;
            standby_done_flag = 1;
        }
    }
    else
    {
        if (++s60 >= 2)
        {
            s60 = 0;
            standby_start_flag = 1;
        }
    }
}
static inline void Timer1_init_1Hz(void)
{
    TCCR1B = 0;
    TCCR1A = 0;
    OCR1A = 7812;
    TIMSK |= (1 << OCIE1A);
    TCCR1B = (1 << WGM12) | (1 << CS12) | (1 << CS10);
}

/* ------------------ Sleep ------------------ */
static inline void nap_idle(void)
{
    set_sleep_mode(SLEEP_MODE_IDLE);
    sleep_enable();
    sleep_cpu();
    sleep_disable();
}

/* ------------------ Framing ------------------ */
static inline void send_frame(uint8_t p)
{
    USART_tx(SYNC_CODE);
    USART_tx(p);
}

/* ------------------ RX (normal channel) ------------------ */
static inline void handle_payload(uint8_t d)
{
    LED_Green();
    switch (d)
    {
    case 'H':
        display_text("Help");
        break;
    case 'O':
        display_text("Over");
        break;
    case 'R':
        display_text("Roger That");
        break;
    case STANDBY_CHAR:
        display_text("Standby RX");
        break;
    default:
        display_text("Unknown");
        break;
    }
    _delay_ms(80);
    LED_Off();
    reset_60s_counter(); // keep in sync on any valid RX
}
static inline uint8_t try_receive_sync_then_payload(unsigned long baud, uint8_t *out)
{
    USART_init_baud(baud);
    uint32_t tchar = (1000000UL * 10UL) / baud + 50, timeout = 12 * tchar;
    while (timeout)
    {
        if (usart_has_byte())
        {
            if (USART_rx() != SYNC_CODE)
                return 0;
            uint32_t t2 = 3 * tchar;
            while (t2)
            {
                if (usart_has_byte())
                {
                    *out = USART_rx();
                    return 1;
                }
                _delay_us(50);
                t2 = (t2 > 50) ? t2 - 50 : 0;
            }
            return 0;
        }
        _delay_us(50);
        timeout = (timeout > 50) ? timeout - 50 : 0;
    }
    return 0;
}
static inline void channel_rx_poll(void)
{
    if (!(UCSRA & (1 << RXC)))
        return;
    unsigned long b = select_baud();
    uint8_t d;
    if (try_receive_sync_then_payload(b, &d))
        handle_payload(d);
    else
    {
        LED_Red();
        _delay_ms(60);
        LED_Off();
        if (UCSRA & (1 << RXC))
            (void)UDR;
        USART_init_baud(b);
    }
}

/* ------------------ ISRs for wake ------------------ */
ISR(INT0_vect) {}
ISR(INT1_vect) {}
ISR(INT2_vect) {}
ISR(USART_RXC_vect) {}

/* ------------------ Main ------------------ */
int main(void)
{
    LCD_init();
    LED_setup();
    ADC_init();
    IO_buttons_init();
    Timer1_init_1Hz();
    sei();
    USART_init_baud(select_baud());
    display_text("Sender Ready");

    for (;;)
    {
        /* 60s standby window */
        if (!standby_active && standby_start_flag)
        {
            standby_start_flag = 0;
            standby_active = 1;
            unsigned long prev_baud = select_baud();

            reset_60s_counter(); // align schedules at window start
            USART_init_baud(STANDBY_BAUD);
            uart_flush();
            display_text("Sender: s");
            s2 = 0;

            while (!standby_done_flag)
            {
                LED_Green();
                send_frame(STANDBY_CHAR);
                _delay_ms(10);
                LED_Off();
                _delay_ms(40); // ~40 frames over 2s
            }
            standby_done_flag = 0;

            USART_init_baud(prev_baud);
            uart_flush();
            display_text("Sender Ready");
            standby_active = 0;
        }

        /* User keys (send + reset counter) */
        if (btn_pressed(&PIND, PD2))
        {
            USART_init_baud(select_baud());
            send_frame('H');
            reset_60s_counter();
            nap_idle();
        }
        if (btn_pressed(&PIND, PD3))
        {
            USART_init_baud(select_baud());
            send_frame('O');
            reset_60s_counter();
            nap_idle();
        }
        if (btn_pressed(&PINB, PB2))
        {
            USART_init_baud(select_baud());
            send_frame('R');
            reset_60s_counter();
            nap_idle();
        }

        channel_rx_poll();
        nap_idle();
    }
}
