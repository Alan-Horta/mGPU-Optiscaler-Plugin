// La imagen sin interfaz del juego. Con ella XeFG deja quieta la interfaz en vez de moverla con la escena. Lo elige
// "UI interpolation", en el menú de dlssg-to-xefg: encendida no hace falta, y no se cruza.
#pragma once

// El juego la da: se puede apagar "UI interpolation". Desde cualquier hilo.
void hudlessOffered();
bool isHudlessOffered();
// Hay que pasársela al generador.
bool wantsHudless();
// En cada frame con wantsHudless(): si llegó. Que falte alguno suelto es normal; muchos seguidos, no.
void hudlessArrived(bool arrived);
bool isHudlessArriving();
