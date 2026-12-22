#pragma once
// Cores do nascer/pôr do sol como keyframes no tempo (progresso 0..1 da fase).
// Sem dependências do Arduino (testável no host).
//
// ESPELHADO NA UI: aquarium-ui/src/lib/solarMath.ts (SUNRISE_KEYFRAMES / SUNSET_KEYFRAMES).
// Ao alterar uma tabela aqui, altere também lá para a prévia bater com a luminária.
#include "gradient.h"

// Cor do nascer do sol: brasa -> laranja -> dourado -> branco quente -> platô.
ColorRGBW corNascerDoSol(float progresso, ColorRGBW plato);

// Cor do pôr do sol: platô -> branco quente -> dourado -> laranja -> índigo -> noite.
ColorRGBW corPorDoSol(float progresso, ColorRGBW plato, ColorRGBW noite);
