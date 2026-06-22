#define F_CPU 16000000UL

#include <avr/io.h>
#include <stdint.h>
#include <string.h>
#include <util/delay.h>

#define UART_BAUD 9600UL
#define UART_UBRR_VALUE ((F_CPU / (16UL * UART_BAUD)) - 1UL)

#define WIFI_SSID "Daniel"
#define WIFI_PASS "KiraRex4433"
#define SERVER_IP "10.27.9.136"
#define SERVER_PORT "3000"
#define LED_AZUL PB4
#define LED_ROJO PB5

#define LOGIN_DENEGADO 0
#define LOGIN_CONCEDIDO 1
#define LOGIN_ERROR 2

// ==========================================
// 1. CONTROLADOR LCD (Puerto D: PD2-PD7)
// ==========================================

static void lcd_write_portd(uint8_t value) {
	PORTD = (PORTD & 0x03) | value; // Preserva PD0/PD1 para UART0.
}

void dataLCD(uint8_t lcdH, uint8_t lcdL) {
	uint8_t temp;
	temp = 0x0C | lcdH; lcd_write_portd(temp); _delay_us(1);
	temp = 0x08 | lcdH; lcd_write_portd(temp); _delay_us(50);

	temp = 0x0C | lcdL; lcd_write_portd(temp); _delay_us(1);
	temp = 0x08 | lcdL; lcd_write_portd(temp); _delay_us(50);
}

void commandLCD(uint8_t lcdH, uint8_t lcdL) {
	uint8_t temp;
	temp = 0x04 | lcdH; lcd_write_portd(temp); _delay_us(1);
	temp = 0x00 | lcdH; lcd_write_portd(temp); _delay_us(50);

	temp = 0x04 | lcdL; lcd_write_portd(temp); _delay_us(1);
	temp = 0x00 | lcdL; lcd_write_portd(temp); _delay_ms(2);
}

void lcd_write_nibble(uint8_t nibble) {
	uint8_t temp = 0x04 | (nibble & 0xF0);
	lcd_write_portd(temp);
	_delay_us(1);
	temp = 0x00 | (nibble & 0xF0);
	lcd_write_portd(temp);
	_delay_ms(5);
}

void lcd_write_cmd(uint8_t cmd) {
	commandLCD(cmd & 0xF0, (cmd << 4) & 0xF0);
}

void lcd_write_data(uint8_t data) {
	dataLCD(data & 0xF0, (data << 4) & 0xF0);
}

void lcd_init(void) {
	DDRD |= 0xFC; // PD2-PD7 como salida. PD0/PD1 quedan para UART.
	_delay_ms(50);

	lcd_write_nibble(0x30);
	lcd_write_nibble(0x30);
	lcd_write_nibble(0x30);
	lcd_write_nibble(0x20);

	lcd_write_cmd(0x28);
	lcd_write_cmd(0x08);
	lcd_write_cmd(0x01);
	_delay_ms(5);
	lcd_write_cmd(0x06);
	lcd_write_cmd(0x0C);
}

void lcd_print(const char* str) {
	while (*str) {
		lcd_write_data(*str++);
	}
}

void lcd_set_cursor(uint8_t row, uint8_t col) {
	uint8_t address = (row == 0) ? 0x80 : 0xC0;
	lcd_write_cmd(address + col);
}

// ==========================================
// 2. UART0 HARDWARE PARA ESP8266 (PD0/PD1)
// ==========================================

void uart_init(void) {
	UBRR0H = (uint8_t)(UART_UBRR_VALUE >> 8);
	UBRR0L = (uint8_t)(UART_UBRR_VALUE);

	UCSR0A = 0x00;
	UCSR0B = (1 << RXEN0) | (1 << TXEN0);
	UCSR0C = (1 << UCSZ01) | (1 << UCSZ00); // 8 bits, sin paridad, 1 stop.
}

uint8_t uart_available(void) {
	return (UCSR0A & (1 << RXC0));
}

char uart_receive(void) {
	while (!uart_available()) {
	}
	return UDR0;
}

void uart_transmit(char data) {
	while (!(UCSR0A & (1 << UDRE0))) {
	}
	UDR0 = data;
}

void uart_print(const char* str) {
	while (*str) {
		uart_transmit(*str++);
	}
}

void uart_print_uint16(uint16_t value) {
	char buffer[6];
	uint8_t index = 0;

	if (value == 0) {
		uart_transmit('0');
		return;
	}

	while (value > 0 && index < sizeof(buffer)) {
		buffer[index++] = (char)('0' + (value % 10));
		value /= 10;
	}

	while (index > 0) {
		uart_transmit(buffer[--index]);
	}
}

void uint16_to_text(uint16_t value, char* output) {
	char temp[6];
	uint8_t index = 0;
	uint8_t out_index = 0;

	if (value == 0) {
		output[0] = '0';
		output[1] = '\0';
		return;
	}

	while (value > 0 && index < sizeof(temp)) {
		temp[index++] = (char)('0' + (value % 10));
		value /= 10;
	}

	while (index > 0) {
		output[out_index++] = temp[--index];
	}

	output[out_index] = '\0';
}

void uart_flush_rx(void) {
	while (uart_available()) {
		(void)UDR0;
	}
}

uint8_t match_token(char received, const char* token, uint8_t* index) {
	if (received == token[*index]) {
		(*index)++;
		if (token[*index] == '\0') {
			*index = 0;
			return 1;
		}
	} else {
		*index = (received == token[0]) ? 1 : 0;
	}

	return 0;
}

uint8_t esp_wait_for(const char* expected, uint16_t timeout_ms) {
	uint8_t index = 0;

	while (timeout_ms > 0) {
		while (uart_available()) {
			if (match_token(uart_receive(), expected, &index)) {
				return 1;
			}
		}

		_delay_ms(1);
		timeout_ms--;
	}

	return 0;
}

uint8_t esp_send_command(const char* command, const char* expected, uint16_t timeout_ms) {
	uart_flush_rx();
	uart_print(command);
	uart_print("\r\n");
	return esp_wait_for(expected, timeout_ms);
}

uint8_t esp8266_init(void) {
	_delay_ms(3000); // Tiempo de arranque del modulo.

	if (!esp_send_command("AT", "OK", 2000)) {
		return 0;
	}

	esp_send_command("ATE0", "OK", 2000);

	if (!esp_send_command("AT+CWMODE=1", "OK", 3000)) {
		return 0;
	}

	uart_flush_rx();
	uart_print("AT+CWJAP=\"");
	uart_print(WIFI_SSID);
	uart_print("\",\"");
	uart_print(WIFI_PASS);
	uart_print("\"\r\n");
	if (!esp_wait_for("OK", 25000)) {
		return 0;
	}

	if (!esp_send_command("AT+CIPMUX=0", "OK", 3000)) {
		return 0;
	}

	return 1;
}

void append_text(char* dest, uint16_t max_len, const char* src) {
	uint16_t pos = (uint16_t)strlen(dest);

	while (*src && pos < (max_len - 1)) {
		dest[pos++] = *src++;
	}

	dest[pos] = '\0';
}

uint8_t esp_read_login_response(uint16_t timeout_ms) {
	uint8_t http_index = 0;
	uint8_t header_index = 0;
	uint8_t true_index = 0;
	uint8_t false_index = 0;
	uint8_t http_detected = 0;
	uint8_t header_detected = 0;
	const char header_end[] = "\r\n\r\n";

	while (timeout_ms > 0) {
		while (uart_available()) {
			char c = uart_receive();

			if (!http_detected) {
				if (match_token(c, "HTTP/", &http_index)) {
					http_detected = 1;
				}
			} else if (match_token(c, header_end, &header_index)) {
				header_detected = 1;
				break;
			}
		}

		if (header_detected) {
			break;
		}

		_delay_ms(1);
		timeout_ms--;
	}

	if (!http_detected || !header_detected || timeout_ms == 0) {
		return LOGIN_ERROR;
	}

	timeout_ms = 3000;
	while (timeout_ms > 0) {
		while (uart_available()) {
			char c = uart_receive();

			if (c == '1') {
				return LOGIN_CONCEDIDO;
			}
			if (c == '0') {
				return LOGIN_DENEGADO;
			}
			if (match_token(c, "true", &true_index)) {
				return LOGIN_CONCEDIDO;
			}
			if (match_token(c, "false", &false_index)) {
				return LOGIN_DENEGADO;
			}
		}

		_delay_ms(1);
		timeout_ms--;
	}

	return LOGIN_ERROR;
}

uint8_t esp_http_login(const char* usuario, const char* password, const char* accion) {
	char body[96];
	char request[380];
	char length_text[6];
	uint16_t request_len;

	body[0] = '\0';
	append_text(body, sizeof(body), "usuario=");
	append_text(body, sizeof(body), usuario);
	append_text(body, sizeof(body), "&clave=");
	append_text(body, sizeof(body), password);
	append_text(body, sizeof(body), "&accion=");
	append_text(body, sizeof(body), accion);

	uint16_to_text((uint16_t)strlen(body), length_text);

	request[0] = '\0';
	append_text(request, sizeof(request), "POST /api/login HTTP/1.1\r\n");
	append_text(request, sizeof(request), "Host: ");
	append_text(request, sizeof(request), SERVER_IP);
	append_text(request, sizeof(request), ":");
	append_text(request, sizeof(request), SERVER_PORT);
	append_text(request, sizeof(request), "\r\n");
	append_text(request, sizeof(request), "Content-Type: application/x-www-form-urlencoded\r\n");
	append_text(request, sizeof(request), "Connection: close\r\n");
	append_text(request, sizeof(request), "Content-Length: ");
	append_text(request, sizeof(request), length_text);
	append_text(request, sizeof(request), "\r\n\r\n");
	append_text(request, sizeof(request), body);

	request_len = (uint16_t)strlen(request);

	uart_flush_rx();
	uart_print("AT+CIPSTART=\"TCP\",\"");
	uart_print(SERVER_IP);
	uart_print("\",");
	uart_print(SERVER_PORT);
	uart_print("\r\n");
	if (!esp_wait_for("OK", 8000)) {
		esp_send_command("AT+CIPCLOSE", "OK", 2000);
		return LOGIN_ERROR;
	}

	_delay_ms(300);

	uart_flush_rx();
	uart_print("AT+CIPSEND=");
	uart_print_uint16(request_len);
	uart_print("\r\n");
	if (!esp_wait_for(">", 5000)) {
		esp_send_command("AT+CIPCLOSE", "OK", 2000);
		return LOGIN_ERROR;
	}

	uart_print(request);

	uint8_t login_ok = esp_read_login_response(12000);
	esp_send_command("AT+CIPCLOSE", "OK", 2000);

	return login_ok;
}

// ==========================================
// 3. CONTROLADORES DE ENTRADA (TTP229 + Botones)
// ==========================================

#define SCL_PIN PC0
#define SDO_PIN PC1
#define BTN_BORRAR PC2
#define BTN_ENVIAR PC3

uint8_t layout_actual = 0;
uint8_t lcd_capture_active = 0;
uint8_t lcd_capture_index = 0;

void lcd_mostrar_teclado(void) {
	lcd_set_cursor(0, 13);
	lcd_print("T");
	lcd_write_data((char)('1' + layout_actual));

	if (lcd_capture_active) {
		lcd_set_cursor(1, lcd_capture_index);
	}
}

void teclado_init(void) {
	DDRC |= (1 << SCL_PIN);
	PORTC |= (1 << SCL_PIN);
	DDRC &= ~(1 << SDO_PIN);
	PORTC |= (1 << SDO_PIN);

	DDRC &= ~((1 << BTN_BORRAR) | (1 << BTN_ENVIAR));
	PORTC |= (1 << BTN_BORRAR) | (1 << BTN_ENVIAR);
}

char teclado_scan(void) {
	const char mapas[3][16] = {
		{'1', '2', '3', '4', '5', '6', '7', '8', '9', '0', 0, 0, 0, 0, 0, 0x01},
		{'A', 'B', 'C', 'D', 'E', 'F', 'G', 'H', 'I', 'J', 'K', 'L', 'M', 'N', 'O', 0x01},
		{'P', 'Q', 'R', 'S', 'T', 'U', 'V', 'W', 'X', 'Y', 'Z', '@', '.', 0, 0, 0x01}
	};

	if (!(PINC & (1 << BTN_ENVIAR))) {
		_delay_ms(300);
		return '\r';
	}

	if (!(PINC & (1 << BTN_BORRAR))) {
		_delay_ms(300);
		return '\b';
	}

	if (PINC & (1 << SDO_PIN)) {
		return 0;
	}

	_delay_us(100);

	char tecla_presionada = 0;

	for (uint8_t i = 0; i < 16; i++) {
		PORTC &= ~(1 << SCL_PIN);
		_delay_us(10);

		if (!(PINC & (1 << SDO_PIN))) {
			tecla_presionada = mapas[layout_actual][i];
		}

		PORTC |= (1 << SCL_PIN);
		_delay_us(10);
	}

	if (tecla_presionada != 0) {
		_delay_ms(300);

		if (tecla_presionada == 0x01) {
			layout_actual++;
			if (layout_actual > 2) {
				layout_actual = 0;
			}
			lcd_mostrar_teclado();
			return 0;
		}

		return tecla_presionada;
	}

	return 0;
}

// ==========================================
// 4. CAPTURA SEGURA DE CREDENCIALES
// ==========================================

void capturar_cadena(char* buffer, uint8_t max_len, uint8_t es_password) {
	uint8_t index = 0;
	char tecla;

	(void)es_password;
	lcd_capture_active = 1;
	lcd_capture_index = 0;
	layout_actual = 0;
	lcd_mostrar_teclado();
	while (1) {
		tecla = teclado_scan();

		if (tecla) {
			if (tecla == '\r') {
				buffer[index] = '\0';
				lcd_capture_active = 0;
				break;
			} else if (tecla == '\b') {
				if (index > 0) {
					index--;
					lcd_capture_index = index;
					lcd_write_cmd(0x10);
					lcd_write_data(' ');
					lcd_write_cmd(0x10);
				}
			} else if (index < max_len) {
				buffer[index++] = tecla;
				lcd_capture_index = index;
				lcd_write_data(tecla);
			}
		}
	}
}

// ==========================================
// 5. MAQUINA DE ESTADOS PRINCIPAL
// ==========================================

int main(void) {
	lcd_init();
	teclado_init();
	uart_init();

	char usuario[16];
	char password[16];
	uint8_t wifi_ready;

	DDRB |= (1 << LED_AZUL) | (1 << LED_ROJO);
	PORTB &= ~((1 << LED_AZUL) | (1 << LED_ROJO));

	lcd_write_cmd(0x01);
	_delay_ms(2);
	lcd_print("Iniciando WiFi");
	lcd_write_cmd(0xC0);
	lcd_print("ESP8266...");
	wifi_ready = esp8266_init();

	lcd_write_cmd(0x01);
	_delay_ms(2);
	if (wifi_ready) {
		lcd_print("WiFi listo");
	} else {
		lcd_print("WiFi no listo");
		lcd_write_cmd(0xC0);
		lcd_print("Revise datos");
	}
	_delay_ms(2000);

	while (1) {
		lcd_write_cmd(0x01);
		_delay_ms(2);
		lcd_print("1. Entrada");
		lcd_write_cmd(0xC0);
		lcd_print("2. Salida");
		lcd_mostrar_teclado();

		char opcion = 0;
		while (opcion != '1' && opcion != '2') {
			opcion = teclado_scan();
		}

		if (opcion == '1' || opcion == '2') {
			const char* accion = (opcion == '2') ? "salida" : "entrada";

			lcd_write_cmd(0x01);
			_delay_ms(2);
			lcd_print("Usuario:");
			lcd_write_cmd(0xC0);
			capturar_cadena(usuario, 15, 0);

			lcd_write_cmd(0x01);
			_delay_ms(2);
			lcd_print("Clave:");
			lcd_write_cmd(0xC0);
			capturar_cadena(password, 15, 1);

			lcd_write_cmd(0x01);
			_delay_ms(2);
			lcd_print("Verificando en");
			lcd_write_cmd(0xC0);
			lcd_print("Base de Datos...");

			if (!wifi_ready) {
				wifi_ready = esp8266_init();
			}

			uint8_t login_result = LOGIN_ERROR;
			if (wifi_ready) {
				login_result = esp_http_login(usuario, password, accion);
			}

			lcd_write_cmd(0x01);
			_delay_ms(2);

			if (login_result == LOGIN_CONCEDIDO) {
				PORTB |= (1 << LED_AZUL);
				PORTB &= ~(1 << LED_ROJO);
				lcd_print("Acceso");
				lcd_write_cmd(0xC0);
				if (opcion == '2') {
					lcd_print("Salida OK");
				} else {
					lcd_print("Entrada OK");
				}
			} else if (login_result == LOGIN_ERROR) {
				PORTB &= ~(1 << LED_AZUL);
				PORTB |= (1 << LED_ROJO);
				lcd_print("Error");
				lcd_write_cmd(0xC0);
				lcd_print("Conexion");
			} else {
				PORTB &= ~(1 << LED_AZUL);
				PORTB |= (1 << LED_ROJO);
				lcd_print("Acceso");
				lcd_write_cmd(0xC0);
				lcd_print("Denegado");
			}

			_delay_ms(3000);
			PORTB &= ~((1 << LED_AZUL) | (1 << LED_ROJO));
		}
	}

	return 0;
}