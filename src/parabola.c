#include <stdint.h>
#include "libBareMetal.h"
#include "utils/keys.h"
#include "utils/debug-print.h"
#define size_t uint64_t

void putpixel(int x, int y, char red, char green, char blue);

unsigned char *frame_buffer;
unsigned char *video_memory;
unsigned char *cli_save;
uint16_t x_res, y_res;
uint8_t depth;

uint64_t frameBufferSize;

void *memcpy(void *dest, const void *src, size_t n)
{
	unsigned char *d = (unsigned char *)dest;
	const unsigned char *s = (const unsigned char *)src;

	while (n--) {
		*d++ = *s++;
	}

	return dest;
}

void switchBuffers()
{
	memcpy(video_memory, frame_buffer, frameBufferSize);
}

void b_system_delay(unsigned long long delay)
{
	asm volatile ("call *0x00100048" : : "c"(6), "a"(delay));
}

// Función encargada de calcular y renderizar la parábola
void draw_parabola(char r, char g, char b)
{
	// El vértice (punto más bajo) estará en el centro horizontal y abajo en vertical
	int center_x = x_res / 2;
	int vertex_y = y_res - 50; 

	// Factor de escala dinámico adaptado a la resolución actual de tu pantalla
	// Evita que la parábola crezca demasiado rápido o lento
	int scale = (x_res * x_res) / (4 * y_res);
	if (scale == 0) scale = 1;

	for (int x = 0; x < x_res; x++)
	{
		// Ecuación matemática: y = ((x - centro)^2 / escala)
		// Restamos el resultado a vertex_y para que abra hacia ARRIBA en coordenadas de pantalla
		long long diff_x = x - center_x;
		int y = vertex_y - ((diff_x * diff_x) / scale);

		// Control de límites para no escribir fuera de la memoria asignada
		if (y >= 0 && y < y_res)
		{
			putpixel(x, y, r, g, b);
		}
	}
}

int main(void)
{
	x_res = *(uint16_t *)(0x5088);
	y_res = *(uint16_t *)(0x508A);
	unsigned char key = 0;
	
	debug_print("Resolution %d x", &x_res);
	debug_print(" %d \n", &y_res);
	debug_print("Commands:\nq to go back to shell\nPress SPACE to continue.", 0);

	while(key != ASCII_SPACE)
	{
		key = b_input();
	}

	video_memory = (unsigned char *)(*(uint64_t *)(0x5080));

	depth = 32;
	frameBufferSize = x_res * y_res * 4;
	frame_buffer = (unsigned char *)(0xFFFF800000F00000);
	cli_save = (unsigned char *)(0xFFFF800001F00000);
	memcpy(cli_save, video_memory, frameBufferSize); 

	// Render inicial estático
	for (int j = 0; j < frameBufferSize; ++j) {
		frame_buffer[j] = 0;
	}
	draw_parabola(0, 255, 0); // Dibuja la parábola en color VERDE
	switchBuffers();

	// Bucle principal de ejecución que espera la tecla de salida
	while(key != ASCII_q && key != ASCII_Q)
	{
		key = b_input();

		// Limpiar pantalla buffer intermedio
		for (int j = 0; j < frameBufferSize; ++j) {
			frame_buffer[j] = 0;
		}

		// Volver a dibujar la parábola (Mantiene la pantalla actualizada)
		draw_parabola(0, 255, 0); 
		switchBuffers();

		b_system_delay(100000); // Pequeña pausa para no saturar la CPU
	}
	
	memcpy(video_memory, cli_save, frameBufferSize); // Restaurar terminal original
}

void putpixel(int x, int y, char red, char green, char blue)
{
	int offset = ((y * x_res) + x) * (depth / 8);
	frame_buffer[offset+0] = blue;
	frame_buffer[offset+1] = green;
	frame_buffer[offset+2] = red;
}

