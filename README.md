# Link Messenger (Wakie Takie)

## Project Overview

**Course:** Microprocessor – Spring 2025
**Instructor:** Dr. Raji
**Student:** Sina Hakimzadeh
**University:** Shiraz University
**Project Due:** September 16, 2025


The **Link Messenger** is a microcontroller-based communication system developed using the **ATmega16/32** running at **8 MHz**. Each unit can operate as both a sender and receiver, adapting dynamically to user input and timer-driven scheduling.

### Key Hardware Features

* **LCD Display:** Shows decoded messages.
* **Bi-color LED:** Provides immediate feedback.
* **Potentiometer:** Used for baud-rate selection.
* **Push-buttons:** Transmit predefined communication codes.

### Software Architecture

The system is modular, with distinct functions managing each subsystem:

* LCD management: `LCD_init`, `LCD_cmd`, `display_text`
* Synchronization: `Timer1_init_1Hz`, `ISR(TIMER1_COMPA_vect)`


## Policies and Operating Principles

### Channel Selection

Baud rates are selected via a potentiometer using the function:

```c
unsigned long select_baud(void);
```

It maps values into discrete baud rates: **4800, 9600, 19200, 115200**, preventing interference between devices.

### Synchronization Code

All transmitted frames begin with:

```c
#define SYNC_CODE 0xAA
```

This ensures correct synchronization, preventing random UART noise from being interpreted as valid data.

### Standby Mechanism

Every 60 seconds, the sender transmits a standby frame:

```c
send_frame(STANDBY_CHAR);
```

The receiver listens within a 2-second window. Both sides reset their counters using:

```c
reset_60s_counter();
```

This keeps communication cycles synchronized.



## Sleep Modes in the Project

Efficient power management is vital for embedded systems. The ATmega16/32 provides multiple sleep modes, each disabling parts of the system to save power.

### Idle Mode (Normal Operation)

The system uses:

```c
nap_idle();
```

This stops the CPU clock but keeps peripherals (UART, Timer1, interrupts) active. It allows instant response to incoming messages or button presses.

### Active Mode (Standby Windows)

During standby synchronization, the CPU remains active to maintain timing precision:

* Sender: `send_frame(STANDBY_CHAR)`
* Receiver: `try_rx_sync_payload_current(...)`

### Potential Future Sleep Modes

* **ADC Noise Reduction Mode:** For improved potentiometer accuracy.
* **Power-down Mode:** For longer inactivity periods.
* **Standby Mode:** Keeps oscillator active for fast wake-up.

### Design Justification

The project prioritizes **communication reliability** over maximum power savings. Idle Mode maintains critical peripherals without compromising synchronization.



## Code Flow and Functional Justification

### LCD and User Feedback

Functions:

* `LCD_init()` – Initializes LCD in 8-bit mode.
* `LCD_cmd()` – Sends commands (clear, reset, etc.).
* `LCD_write()` – Writes a single character.
* `display_text()` – Displays entire strings.

Example: Displays "Help" when the 'H' button is pressed.

### LED Indicators

Functions:

* `LED_setup()`
* `LED_Red()`
* `LED_Green()`
* `LED_Off()`

These indicate system status (e.g., transmitting, receiving, or errors).

### ADC and Baud Selection

Functions:

* `ADC_init()`
* `ADC_read(uint8_t ch)`
* `select_baud()`

Converts potentiometer values to baud rates, allowing intuitive “channel” tuning.

### UART Communication

Functions:

* `USART_init_baud(unsigned long baud)`
* `USART_tx(uint8_t d)`
* `USART_rx(void)`
* `try_rx_sync_payload_current(uint8_t *out, unsigned long baud)`

Sender function:

```c
void send_frame(uint8_t p);
```

This prepends the sync code to each message.

### Button Handling

Functions:

* `IO_buttons_init()`
* `btn_pressed(volatile uint8_t *pin, uint8_t bit)`

Includes debouncing logic to prevent multiple detections per press.

### Timer and Scheduler

Functions:

* `Timer1_init_1Hz()`
* `ISR(TIMER1_COMPA_vect)`
* `reset_60s_counter()`

These ensure accurate timing for the 60-second standby cycle.

### Standby Operation

* **Sender:** Calls `send_frame(STANDBY_CHAR)` repeatedly.
* **Receiver:** Uses `try_rx_sync_payload_current()` at 34800 baud.
* Both call `reset_60s_counter()` on success.

### Sleep Management

Uses `nap_idle()` to maintain responsiveness while saving energy.



## Sender vs Receiver Roles

| Aspect         | Sender Functions                      | Receiver Functions                         |
| -- | - |  |
| Normal Traffic | `send_frame()`, `reset_60s_counter()` | `channel_rx_poll()`, `handle_payload()`    |
| Standby Cycle  | `send_frame(STANDBY_CHAR)`            | `try_rx_sync_payload_current()`            |
| LED Feedback   | `LED_Green` while transmitting        | `LED_Green` on success, `LED_Red` on error |
| Counter Sync   | `reset_60s_counter()` on send         | `reset_60s_counter()` on receive           |



## Optimized System Behavior

The system design achieves the following:

* **Clarity:** The LCD clearly communicates message states.
* **Reliability:** `SYNC_CODE` ensures data alignment.
* **Usability:** `select_baud()` enables simple tuning.
* **Efficiency:** `nap_idle()` and timer scheduling reduce CPU waste.



## Proteus Design

The circuit was implemented and validated in **Proteus**, demonstrating hardware feasibility of the Link Messenger system.

