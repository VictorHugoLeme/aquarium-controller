// Testes no host: pio test -e native
#include <unity.h>
#include "gradient.h"

static void assertCor(ColorRGBW esperado, ColorRGBW obtido) {
  TEST_ASSERT_EQUAL_UINT8(esperado.r, obtido.r);
  TEST_ASSERT_EQUAL_UINT8(esperado.g, obtido.g);
  TEST_ASSERT_EQUAL_UINT8(esperado.b, obtido.b);
  TEST_ASSERT_EQUAL_UINT8(esperado.w, obtido.w);
}

void setUp() {}
void tearDown() {}

void test_extremidades_mantem_cor_das_pontas() {
  GradientStop s[] = {{0.2f, {255, 0, 0, 0}}, {0.8f, {0, 0, 255, 100}}};
  uint8_t n = prepararGradiente(s, 2);
  assertCor({255, 0, 0, 0}, corNoGradiente(s, n, 0.0f));
  assertCor({255, 0, 0, 0}, corNoGradiente(s, n, 0.2f));
  assertCor({0, 0, 255, 100}, corNoGradiente(s, n, 0.8f));
  assertCor({0, 0, 255, 100}, corNoGradiente(s, n, 1.0f));
}

void test_interpola_linearmente_entre_paradas() {
  GradientStop s[] = {{0.0f, {0, 0, 0, 0}}, {1.0f, {200, 100, 50, 255}}};
  uint8_t n = prepararGradiente(s, 2);
  assertCor({100, 50, 25, 128}, corNoGradiente(s, n, 0.5f));
}

void test_tres_paradas_usa_segmento_correto() {
  GradientStop s[] = {{0.0f, {0, 0, 255, 0}}, {0.5f, {255, 255, 255, 128}}, {1.0f, {0, 0, 255, 0}}};
  uint8_t n = prepararGradiente(s, 3);
  assertCor({255, 255, 255, 128}, corNoGradiente(s, n, 0.5f));
  assertCor({128, 128, 255, 64}, corNoGradiente(s, n, 0.25f));
  assertCor({128, 128, 255, 64}, corNoGradiente(s, n, 0.75f));
}

void test_paradas_desordenadas_sao_ordenadas() {
  GradientStop s[] = {{1.0f, {0, 0, 255, 0}}, {0.0f, {255, 0, 0, 0}}};
  uint8_t n = prepararGradiente(s, 2);
  TEST_ASSERT_EQUAL_FLOAT(0.0f, s[0].p);
  assertCor({255, 0, 0, 0}, corNoGradiente(s, n, 0.0f));
  assertCor({0, 0, 255, 0}, corNoGradiente(s, n, 1.0f));
}

void test_posicoes_fora_da_faixa_sao_limitadas() {
  GradientStop s[] = {{-0.5f, {10, 10, 10, 10}}, {1.5f, {20, 20, 20, 20}}};
  prepararGradiente(s, 2);
  TEST_ASSERT_EQUAL_FLOAT(0.0f, s[0].p);
  TEST_ASSERT_EQUAL_FLOAT(1.0f, s[1].p);
}

void test_paradas_na_mesma_posicao_nao_dividem_por_zero() {
  GradientStop s[] = {{0.0f, {0, 0, 0, 0}}, {0.5f, {255, 0, 0, 0}}, {0.5f, {0, 255, 0, 0}}, {1.0f, {0, 0, 255, 0}}};
  uint8_t n = prepararGradiente(s, 4);
  ColorRGBW c = corNoGradiente(s, n, 0.5f);
  TEST_ASSERT_TRUE(c.r == 255 || c.g == 255); // borda dura, sem NaN/lixo
}

void test_limita_a_oito_paradas() {
  GradientStop s[10] = {};
  TEST_ASSERT_EQUAL_UINT8(GRADIENTE_MAX_STOPS, prepararGradiente(s, 10));
}

int main() {
  UNITY_BEGIN();
  RUN_TEST(test_extremidades_mantem_cor_das_pontas);
  RUN_TEST(test_interpola_linearmente_entre_paradas);
  RUN_TEST(test_tres_paradas_usa_segmento_correto);
  RUN_TEST(test_paradas_desordenadas_sao_ordenadas);
  RUN_TEST(test_posicoes_fora_da_faixa_sao_limitadas);
  RUN_TEST(test_paradas_na_mesma_posicao_nao_dividem_por_zero);
  RUN_TEST(test_limita_a_oito_paradas);
  return UNITY_END();
}
