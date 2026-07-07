#include <stdint.h>

// Enlace con las funciones nativas en ensamblador/C del kernel BareMetal OS
extern "C" {
    #include "libBareMetal.h"
    #include "utils/keys.h"
    
	void putpixel(int x, int y, char red, char green, char blue);
}

#define size_t uint64_t

unsigned char *frame_buffer;
unsigned char *video_memory;
unsigned char *cli_save;

uint16_t x_res, y_res;
uint8_t depth;
uint64_t frameBufferSize;

// al pasar de char a char32_t pasamos a un sistema de ancho fijo de 32 bits en vez de 8 bits
// char[]  -> utf-8 tamaño variable 8...32 bits
// char32_t -> utf-32 tamaño fijo 32 bits ctes
struct Dict {
    char32_t clave;      // Cambiado a char32_t
    uint8_t mapa[8];     // El valor será el array de 8 bytes con el dibujo del píxel
};

// Array puro indexado de 10 elementos (0 al 9) -> Acceso instantáneo O(1)
const uint8_t numeros_font8x8[10][8] = {
    {0x3C, 0x46, 0x4A, 0x52, 0x62, 0x3C, 0x00, 0x00}, // Índice 0
    {0x18, 0x28, 0x08, 0x08, 0x08, 0x3E, 0x00, 0x00}, // Índice 1
	{0x3C, 0x42, 0x02, 0x3C, 0x40, 0x7E, 0x00, 0x00}, // Índice 2
	{0x3C, 0x42, 0x1C, 0x02, 0x42, 0x3C, 0x00, 0x00}, // Índice 3
	{0x08, 0x18, 0x28, 0x48, 0x7E, 0x08, 0x00, 0x00}, // Índice 4
	{0x7E, 0x40, 0x7C, 0x02, 0x42, 0x3C, 0x00, 0x00}, // Índice 5
	{0x3C, 0x40, 0x7C, 0x42, 0x42, 0x3C, 0x00, 0x00}, // Índice 6
	{0x7E, 0x02, 0x04, 0x08, 0x10, 0x10, 0x00, 0x00}, // Índice 7
	{0x3C, 0x42, 0x3C, 0x42, 0x42, 0x3C, 0x00, 0x00}, // Índice 8
	{0x3C, 0x42, 0x3E, 0x02, 0x02, 0x3C, 0x00, 0x00}  // Índice 9
};

// O(n)
Dict font8x8[] = {
    { U':', {0x00, 0x00, 0x18, 0x18, 0x00, 0x18, 0x18, 0x00} },
    { U' ', {0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00} }, // Espacio
    { U'°', {0x38, 0x44, 0x44, 0x38, 0x00, 0x00, 0x00, 0x00} }, // Grado NO º
    { U'A', {0x3C, 0x42, 0x42, 0x7E, 0x42, 0x42, 0x00, 0x00} },
    { U'V', {0x42, 0x42, 0x42, 0x42, 0x42, 0x3C, 0x00, 0x00} },
    { U'T', {0x7E, 0x18, 0x18, 0x18, 0x18, 0x18, 0x00, 0x00} },
    { U'F', {0x7E, 0x40, 0x78, 0x40, 0x40, 0x40, 0x00, 0x00} }
};

void draw_char(char32_t c, int x, int y, char r, char g, char b) {
    int total_caracteres = sizeof(font8x8) / sizeof(font8x8[0]);
    int idx = -1;

    // Buscamos el carácter en nuestro diccionario manual
    for (int i = 0; i < total_caracteres; i++) {
        if (font8x8[i].clave == c) {
            idx = i;
            break;
        }
    }

    // Si el carácter no está en el diccionario (ej. un espacio no programado), no dibujamos nada
    if (idx == -1) return; 

    // Dibujamos el mapa de bits del carácter encontrado
    for (int row = 0; row < 8; row++) {
        for (int col = 0; col < 8; col++) {
            if ((font8x8[idx].mapa[row] >> (7 - col)) & 1) {
                putpixel(x + col*2,     y + row*2,     r, g, b);
                putpixel(x + col*2 + 1, y + row*2,     r, g, b);
                putpixel(x + col*2,     y + row*2 + 1, r, g, b);
                putpixel(x + col*2 + 1, y + row*2 + 1, r, g, b);
            }
        }
    }
}

void draw_string(const char32_t *str, int x, int y, char r, char g, char b) {
    while (*str) {
        draw_char(*str, x, y, r, g, b);
        x += 18;
        str++;
    }
}

void draw_digit_O1(char32_t c, int x, int y, char r, char g, char b) {
    if (c >= U'0' && c <= U'9') {
        int idx = c - U'0'; // Acceso instantáneo en O(1) calculando el índice directo

        // Renderizado del mapa de bits sin pasar por ningún bucle de búsqueda
        for (int row = 0; row < 8; row++) {
            for (int col = 0; col < 8; col++) {
                if ((numeros_font8x8[idx][row] >> (7 - col)) & 1) {
                    putpixel(x + col*2,     y + row*2,     r, g, b);
                    putpixel(x + col*2 + 1, y + row*2,     r, g, b);
                    putpixel(x + col*2,     y + row*2 + 1, r, g, b);
                    putpixel(x + col*2 + 1, y + row*2 + 1, r, g, b);
                }
            }
        }
    }
}

void draw_number(int num, int x, int y, char r, char g, char b) {
	if (num < 0) num = 0;
    if (num > 999) num = 999;

	// Extraemos los caracteres numéricos puros de forma matemática
    char32_t digito_centena = (num / 100) + U'0';
    char32_t digito_decena  = ((num % 100) / 10) + U'0';
    char32_t digito_unidad  = (num % 10) + U'0';
    
    // Pintamos cada dígito con acceso instantáneo O(1) avanzando 18 píxeles por columna
    draw_digit_O1(digito_centena, x,      y, r, g, b);
    draw_digit_O1(digito_decena,  x + 18, y, r, g, b);
    draw_digit_O1(digito_unidad,  x + 36, y, r, g, b);
}

// --- TABLAS DE BÚSQUEDA O(1) ---
const int16_t SIN_LUT[91] = {
    0, 4, 8, 13, 17, 22, 26, 31, 35, 40, 44, 48, 53, 57, 61, 66, 70, 74, 79, 83,
    87, 91, 95, 100, 104, 108, 112, 116, 120, 124, 128, 131, 135, 139, 143, 146, 150, 154, 157, 161,
    164, 167, 171, 174, 177, 181, 184, 187, 190, 193, 196, 198, 201, 204, 207, 209, 212, 214, 217, 219,
    221, 223, 226, 228, 230, 232, 233, 235, 237, 238, 240, 241, 243, 244, 246, 247, 248, 249, 250, 251,
    252, 253, 254, 254, 255, 255, 255, 256, 256, 256, 256
};

const int16_t COS_LUT[91] = {
    256, 256, 256, 256, 255, 255, 255, 254, 254, 253, 252, 251, 250, 249, 248, 247, 246, 244, 243, 241,
    240, 238, 237, 235, 233, 232, 230, 228, 226, 223, 221, 219, 217, 214, 212, 209, 207, 204, 201, 198,
    196, 193, 190, 187, 184, 181, 177, 174, 171, 167, 164, 161, 157, 154, 150, 146, 143, 139, 135, 131,
    128, 124, 120, 116, 112, 108, 104, 100, 95, 91, 87, 83, 79, 74, 70, 66, 61, 57, 53, 48,
    44, 40, 35, 31, 26, 22, 17, 13, 8, 4, 0
};

extern "C" void *memcpy(void *dest, const void *src, size_t n) {
	unsigned char *d = (unsigned char *)dest;
	const unsigned char *s = (const unsigned char *)src;
	while (n--) { *d++ = *s++; }
	return dest;
}

void switchBuffers() { memcpy(video_memory, frame_buffer, frameBufferSize); }

inline uint64_t read_tsc() {
    uint32_t lo, hi;
    asm volatile ("rdtsc" : "=a"(lo), "=d"(hi));
    return ((uint64_t)hi << 32) | lo;
}

void draw_projectile(int cx, int cy, int radius, char r, char g, char b) {
	for (int y = -radius; y <= radius; y++) {
		for (int x = -radius; x <= radius; x++) {
			if (x*x + y*y <= radius*radius) {
				int px = cx + x;
				int py = cy + y;
				if (px >= 0 && px < x_res && py >= 0 && py < y_res) putpixel(px, py, r, g, b);
			}
		}
	}
}

void draw_line(int x0, int y0, int x1, int y1, char r, char g, char b) {
	int dx = (x1 - x0 >= 0) ? x1 - x0 : x0 - x1;
	int sx = x0 < x1 ? 1 : -1;
	int dy = (y1 - y0 >= 0) ? y1 - y0 : y0 - y1;
	int sy = y0 < y1 ? 1 : -1;
	int err = (dx > dy ? dx : -dy) / 2, e2;
	while (1) {
		if (x0 >= 0 && x0 < x_res && y0 >= 0 && y0 < y_res) putpixel(x0, y0, r, g, b);
		if (x0 == x1 && y0 == y1) break;
		e2 = err;
		if (e2 > -dx) { err -= dy; x0 += sx; }
		if (e2 <  dy) { err += dx; y0 += sy; }
	}
}

// Estructura para almacenar las coordenadas históricas del rastro
struct Point2D {
	int x;
	int y;
};

extern "C" int main(void)
{
	x_res = *(uint16_t *)(0x5088);
	y_res = *(uint16_t *)(0x508A);
	unsigned char key = 0;

	video_memory = (unsigned char *)(*(uint64_t *)(0x5080));
	depth = 32;
	frameBufferSize = x_res * y_res * 4;
	frame_buffer = (unsigned char *)(0xFFFF800000F00000);
	cli_save = (unsigned char *)(0xFFFF800001F00000);
	memcpy(cli_save, video_memory, frameBufferSize);

	int UI_HEIGHT = 60; 
	int angle = 45;      
	
	int velocity = 60;   
	int v_max = 300;

	int gravity = 10;    

	int start_x = 50;
	int start_y = y_res - 50;

	int p_active = 0;
	int p_x = 0, p_y = 0, p_time = 0;

	// Mecánica 1: Estructuras del Rastro de Trayectoria
	Point2D trail[500];
	int trail_count = 0;

	// Mecánica 2: Parámetros del Objetivo (Caja a derribar tipo Angry Birds)
	int target_x = x_res - 120;
	int target_y = y_res - 95; // Justo apoyado en el suelo verde
	int target_w = 40;
	int target_h = 50;
	int target_hit = 0;

	// --- CONFIGURACIÓN DE TIEMPO FIJO (60 FPS) ---
	uint64_t last_tsc = read_tsc();
	int fps_counter = 0;
	int current_fps = 0;
    
	uint64_t cpu_hz_per_second = 2500000000ULL; 
	uint64_t target_cycles_per_frame = cpu_hz_per_second / 60; 
	uint64_t frame_start_tsc = read_tsc();

	while(key != ASCII_q && key != ASCII_Q)
	{
		key = b_input(); 

		// COMPLETADO: Bloque switch de entrada de teclado de tu mensaje anterior
		switch(key) {
			case ASCII_w: case ASCII_W: if (angle < 90) angle += 5; break;
			case ASCII_s: case ASCII_S: if (angle > 0) angle -= 5; break;
			case ASCII_d: case ASCII_D: if (velocity < v_max) velocity += 5; break;
			case ASCII_a: case ASCII_A: if (velocity > 10) velocity -= 5; break;
			case ASCII_SPACE: 
				p_active = 1; 
				p_time = 0; 
				trail_count = 0; // Al reiniciar el tiro limpiamos el rastro anterior
				target_hit = 0;
				break;
		}

		if (p_active) {
			p_time++;
			int current_x = start_x + ((velocity * COS_LUT[angle] * p_time) / 256) / 10;
			int height = ((velocity * SIN_LUT[angle] * p_time) / 256) / 10 - (gravity * p_time * p_time) / 20;
			int current_y = start_y - height;

			// Guardar coordenada actual en la estela del rastro si hay espacio
			if (trail_count < 500 && p_time % 2 == 0) {
				trail[trail_count].x = current_x;
				trail[trail_count].y = current_y;
				trail_count++;
			}

			// Lógica de colisión con la diana/bloque objetivo
			if (current_x >= target_x && current_x <= (target_x + target_w) &&
				current_y >= target_y && current_y <= (target_y + target_h)) {
				target_hit = 1;
				p_active = 0; // Detener proyectil al dar en el blanco
			}
			// Colisión contra el suelo o si invade el panel superior
			else if (current_y >= y_res - 45 || current_x >= x_res || current_y < UI_HEIGHT) {
				p_active = 0;
			} else {
				p_x = current_x;
				p_y = current_y;
			}
		}

		// --- CONTEO DE FPS ---
		fps_counter++;
		uint64_t current_tsc = read_tsc();
		if (current_tsc - last_tsc >= cpu_hz_per_second) {
			current_fps = fps_counter;
			fps_counter = 0;
			last_tsc = current_tsc;
		}

		// --- RENDERIZADO GENERAL ---
		// Borrado de pantalla masivo optimizado de 64 bits en O(1)
		uint64_t *long_frame_buffer = (uint64_t*)frame_buffer; // <-- Corregido: añadido el asterisco '*'
		uint64_t total_quads = frameBufferSize / 8;
		for (uint64_t j = 0; j < total_quads; ++j) {
			long_frame_buffer[j] = 0;
		}

		// PANEL 1: Zona de simulación (Abajo)
		// Dibujado del suelo verde
		for (int x = 0; x < x_res; x++) {
			for (int sy = y_res - 45; sy < y_res; sy++) putpixel(x, sy, 34, 139, 34);
		}

		// Dibujado del Bloque Objetivo (Diana)
		for (int tx = target_x; tx < target_x + target_w; tx++) {
			for (int ty = target_y; ty < target_y + target_h; ty++) {
				if (target_hit) {
					putpixel(tx, ty, 255, 69, 0); // Rojo-Naranja brillante si fue destruido
				} else {
					putpixel(tx, ty, 205, 133, 63); // Color madera/bloque clásico
				}
			}
		}

		// Dibujado de la estela / rastro permanente de la parábola
		for (int t = 0; t < trail_count; t++) {
			if (trail[t].y >= UI_HEIGHT && trail[t].y < y_res - 45 && trail[t].x < x_res) {
				putpixel(trail[t].x,     trail[t].y,     255, 215, 0); // Puntos amarillos
				putpixel(trail[t].x + 1, trail[t].y,     255, 215, 0);
				putpixel(trail[t].x,     trail[t].y + 1, 255, 215, 0);
			}
		}

		// Vector guía naranja del cañón
		int vector_x = start_x + (COS_LUT[angle] * velocity) / 400;
		int vector_y = start_y - (SIN_LUT[angle] * velocity) / 400;
		draw_line(start_x, start_y, vector_x, vector_y, 255, 165, 0);

		// Proyectil de juego
		if (p_active) draw_projectile(p_x, p_y, 6, 255, 0, 0);
		else if (!target_hit) draw_projectile(start_x, start_y, 6, 120, 120, 120);

		// PANEL 2: HUD del Panel Superior (Estático)
		for (int x = 0; x < x_res; x++) {
			for (int y = 0; y < UI_HEIGHT; y++) putpixel(x, y, 40, 40, 40);
		}

		for (int x = 0; x < x_res; x++) putpixel(x, UI_HEIGHT, 255, 255, 255);

		// Dibujado de textos usando cadenas de ancho fijo UTF-32 (U"")
		draw_string(U"A:", 20, 20, 255, 255, 255);
		draw_number(angle, 60, 20, 0, 255, 0);
		draw_string(U"°", 120, 20, 0, 255, 0);

		draw_string(U"V:", 180, 20, 255, 255, 255);
		draw_number(velocity, 220, 20, 0, 255, 0);

		draw_string(U"T:", 340, 20, 255, 255, 255);
		draw_number(p_time, 380, 20, 255, 165, 0);

		draw_string(U"F:", 500, 20, 255, 255, 255);
		draw_number(current_fps, 540, 20, 255, 255, 0);

		// --- EL CORAZÓN DEL FIXED UPDATE POR HARDWARE ---
		while ((read_tsc() - frame_start_tsc) < target_cycles_per_frame) {
			asm volatile("pause");
		}

		frame_start_tsc = read_tsc();

		switchBuffers();
	}

	memcpy(video_memory, cli_save, frameBufferSize);
	return 0;
}

extern "C" void putpixel(int x, int y, char red, char green, char blue) {
	int offset = ((y * x_res) + x) * (depth / 8);
	frame_buffer[offset+0] = blue;
	frame_buffer[offset+1] = green;
	frame_buffer[offset+2] = red;
}
