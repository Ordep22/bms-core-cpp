// ProfileEstimateModel (Req. 4). Testes a escrever (um TEST por linha):
//   1. Antes de qualquer estimate(), lastEstimate().valid == false
//   2. Tensão em vMin  -> SoC 0;  em vMax -> SoC 100
//   3. Tensão acima de vMax -> SoC limitado em 100 (e abaixo de vMin, em 0)
//   4. Perfil Healthy / Aged / EndOfLife -> SoH e RUL esperados
//   5. Tensão <= 0 -> valid == false, timestamp atualizado, números antigos mantidos
//   6. lastEstimate() não recalcula: duas leituras seguidas dão o mesmo resultado
//   7. timestamp_ms de lastEstimate() == o passado ao estimate()
// Dica: monte o vetor com  FeatureVector f{3.5f, 1.0f, 25.0f};
// Mutation check: troque 100.0f por 99.0f no SoC e veja o teste 2 falhar.
#include <gtest/gtest.h>
#include "bms/ProfileEstimateModel.hpp"

using bms::Estimate;
using bms::EstimateProfile;
using bms::FeatureVector;
using bms::ProfileEstimateModel;

// 1. Antes de qualquer estimate(), lastEstimate().valid == false
TEST(ProfileEstimateModel, AntesDeEstimarOResultadoNaoEValido) {
    const ProfileEstimateModel modelo;
    EXPECT_FALSE(modelo.lastEstimate().valid);
}

// 2. Tensão em vMin -> SoC 0; em vMax -> SoC 100
//    (limites padrão: vMin = 2.8 V, vMax = 4.2 V; 3.5 V fica no meio)
TEST(ProfileEstimateModel, TensaoEmVMinDaSocZeroEmVMaxDaSoc100) {
    ProfileEstimateModel modelo;

    modelo.estimate(FeatureVector{2.8f, 1.0f, 25.0f}, 100);
    EXPECT_FLOAT_EQ(modelo.lastEstimate().soc_percentage, 0.0f);

    modelo.estimate(FeatureVector{4.2f, 1.0f, 25.0f}, 200);
    EXPECT_FLOAT_EQ(modelo.lastEstimate().soc_percentage, 100.0f);

    modelo.estimate(FeatureVector{3.5f, 1.0f, 25.0f}, 300);
    EXPECT_NEAR(modelo.lastEstimate().soc_percentage, 50.0f, 1e-3f);
}

// 3. Tensão acima de vMax -> SoC limitado em 100 (e abaixo de vMin, em 0)
TEST(ProfileEstimateModel, TensaoForaDaFaixaLimitaOSoc) {
    ProfileEstimateModel modelo;

    modelo.estimate(FeatureVector{5.0f, 1.0f, 25.0f}, 100);
    EXPECT_FLOAT_EQ(modelo.lastEstimate().soc_percentage, 100.0f);

    modelo.estimate(FeatureVector{2.0f, 1.0f, 25.0f}, 200);  // > 0: leitura válida
    EXPECT_FLOAT_EQ(modelo.lastEstimate().soc_percentage, 0.0f);
}

// 4. Perfil Healthy / Aged / EndOfLife -> SoH e RUL esperados
TEST(ProfileEstimateModel, PerfilDefineSohERul) {
    const FeatureVector f{3.5f, 1.0f, 25.0f};

    ProfileEstimateModel saudavel(EstimateProfile::Healthy);
    saudavel.estimate(f, 1);
    EXPECT_FLOAT_EQ(saudavel.lastEstimate().soh_percentage, 100.0f);
    EXPECT_FLOAT_EQ(saudavel.lastEstimate().rul_cycles, 1000.0f);

    ProfileEstimateModel envelhecida(EstimateProfile::Aged);
    envelhecida.estimate(f, 1);
    EXPECT_FLOAT_EQ(envelhecida.lastEstimate().soh_percentage, 85.0f);
    EXPECT_FLOAT_EQ(envelhecida.lastEstimate().rul_cycles, 400.0f);

    ProfileEstimateModel fimDeVida(EstimateProfile::EndOfLife);
    fimDeVida.estimate(f, 1);
    EXPECT_FLOAT_EQ(fimDeVida.lastEstimate().soh_percentage, 70.0f);
    EXPECT_FLOAT_EQ(fimDeVida.lastEstimate().rul_cycles, 50.0f);

    // setProfile() troca o perfil para as próximas estimativas
    saudavel.setProfile(EstimateProfile::EndOfLife);
    saudavel.estimate(f, 2);
    EXPECT_FLOAT_EQ(saudavel.lastEstimate().soh_percentage, 70.0f);
    EXPECT_FLOAT_EQ(saudavel.lastEstimate().rul_cycles, 50.0f);
}

// 5. Tensão <= 0 -> valid == false, timestamp atualizado, números antigos mantidos
TEST(ProfileEstimateModel, TensaoNaoPositivaInvalidaMantendoNumerosAntigos) {
    ProfileEstimateModel modelo(EstimateProfile::Aged);
    modelo.estimate(FeatureVector{3.5f, 1.0f, 25.0f}, 100);
    const Estimate antes = modelo.lastEstimate();
    ASSERT_TRUE(antes.valid);

    modelo.estimate(FeatureVector{0.0f, 1.0f, 25.0f}, 200);   // sensor em curto
    Estimate depois = modelo.lastEstimate();
    EXPECT_FALSE(depois.valid);
    EXPECT_EQ(depois.timestamp_ms, 200u);
    EXPECT_FLOAT_EQ(depois.soc_percentage, antes.soc_percentage);
    EXPECT_FLOAT_EQ(depois.soh_percentage, antes.soh_percentage);
    EXPECT_FLOAT_EQ(depois.rul_cycles, antes.rul_cycles);

    modelo.estimate(FeatureVector{-0.5f, 1.0f, 25.0f}, 300);  // negativa também
    depois = modelo.lastEstimate();
    EXPECT_FALSE(depois.valid);
    EXPECT_EQ(depois.timestamp_ms, 300u);
    EXPECT_FLOAT_EQ(depois.soc_percentage, antes.soc_percentage);
}

// 6. lastEstimate() não recalcula: duas leituras seguidas dão o mesmo resultado
TEST(ProfileEstimateModel, LastEstimateNaoRecalcula) {
    ProfileEstimateModel modelo(EstimateProfile::Aged);
    modelo.estimate(FeatureVector{3.5f, 1.0f, 25.0f}, 123);

    const Estimate a = modelo.lastEstimate();
    const Estimate b = modelo.lastEstimate();

    EXPECT_EQ(a.valid, b.valid);
    EXPECT_EQ(a.timestamp_ms, b.timestamp_ms);
    EXPECT_FLOAT_EQ(a.soc_percentage, b.soc_percentage);
    EXPECT_FLOAT_EQ(a.soh_percentage, b.soh_percentage);
    EXPECT_FLOAT_EQ(a.rul_cycles, b.rul_cycles);
}

// 7. timestamp_ms de lastEstimate() == o passado ao estimate()
TEST(ProfileEstimateModel, TimestampDaEstimativaEOPassadoAoEstimate) {
    ProfileEstimateModel modelo;
    modelo.estimate(FeatureVector{3.5f, 1.0f, 25.0f}, 98765);
    EXPECT_EQ(modelo.lastEstimate().timestamp_ms, 98765u);
}