// Testes no host: pio test -e native
#include <unity.h>
#include "circadian_colors.h"

static const ColorRGBW PLATO = {0xe2, 0xe8, 0xf0, 0x80};
static const ColorRGBW NOITE = {0, 0, 255, 0};

void setUp() {}
void tearDown() {}

static void assertCor(ColorRGBW e, ColorRGBW o) {
  TEST_ASSERT_EQUAL_UINT8(e.r, o.r);
  TEST_ASSERT_EQUAL_UINT8(e.g, o.g);
  TEST_ASSERT_EQUAL_UINT8(e.b, o.b);
  TEST_ASSERT_EQUAL_UINT8(e.w, o.w);
}

void test_nascer_comeca_em_brasa_e_termina_no_plato() {
  ColorRGBW c0 = corNascerDoSol(0.0f, PLATO);
  TEST_ASSERT_EQUAL_UINT8(255, c0.r);
  TEST_ASSERT_TRUE(c0.g < 60 && c0.b == 0 && c0.w == 0);
  assertCor(PLATO, corNascerDoSol(1.0f, PLATO));
}

// O problema original: no meio do nascer a cor era rosa/salmão (azul ≈ verde).
// Luz do sol quente tem sempre R >= G >= B.
void test_nascer_e_sempre_quente_nunca_rosa() {
  for (int i = 0; i <= 75; i++) {
    ColorRGBW c = corNascerDoSol(i / 100.0f, PLATO);
    TEST_ASSERT_TRUE_MESSAGE(c.r >= c.g && c.g >= c.b, "nascer deve ser quente (R>=G>=B)");
  }
}

void test_w_sobe_monotonico_ate_o_plato() {
  uint8_t anterior = 0;
  for (int i = 0; i <= 100; i++) {
    ColorRGBW c = corNascerDoSol(i / 100.0f, PLATO);
    TEST_ASSERT_TRUE(c.w >= anterior);
    TEST_ASSERT_TRUE(c.w <= PLATO.w);
    anterior = c.w;
  }
}

void test_por_comeca_no_plato_e_termina_na_noite() {
  assertCor(PLATO, corPorDoSol(0.0f, PLATO, NOITE));
  assertCor(NOITE, corPorDoSol(1.0f, PLATO, NOITE));
}

// O problema original: no fim do pôr do sol, vermelho -> azul passava por magenta.
// Na transição para a noite, o vermelho deve cair bem abaixo do azul.
void test_por_sem_magenta_no_crepusculo() {
  for (int i = 85; i <= 100; i++) {
    ColorRGBW c = corPorDoSol(i / 100.0f, PLATO, NOITE);
    TEST_ASSERT_TRUE_MESSAGE(c.r * 2 < c.b, "crepusculo deve ser azulado, nao magenta");
  }
  ColorRGBW c88 = corPorDoSol(0.88f, PLATO, NOITE);
  TEST_ASSERT_TRUE(c88.r < 40);
}

void test_plato_sem_w_mantem_w_zero_nas_transicoes() {
  ColorRGBW semW = {0xe2, 0xe8, 0xf0, 0x00};
  for (int i = 0; i <= 100; i++) {
    TEST_ASSERT_EQUAL_UINT8(0, corNascerDoSol(i / 100.0f, semW).w);
    TEST_ASSERT_EQUAL_UINT8(0, corPorDoSol(i / 100.0f, semW, NOITE).w);
  }
}

int main() {
  UNITY_BEGIN();
  RUN_TEST(test_nascer_comeca_em_brasa_e_termina_no_plato);
  RUN_TEST(test_nascer_e_sempre_quente_nunca_rosa);
  RUN_TEST(test_w_sobe_monotonico_ate_o_plato);
  RUN_TEST(test_por_comeca_no_plato_e_termina_na_noite);
  RUN_TEST(test_por_sem_magenta_no_crepusculo);
  RUN_TEST(test_plato_sem_w_mantem_w_zero_nas_transicoes);
  return UNITY_END();
}
