// CsvDataSource (Req. 1): leitura de CSV na camada platform_desktop.
//
// Cada teste cria o seu próprio CSV temporário (TempFile), sem depender de
// data_csv/. As colunas são sempre configuradas de forma explícita.
#include <gtest/gtest.h>

#include "bms/CsvDataSource.hpp"
#include "test_support_tempfile.hpp"

using bms::BatteryTelemetry;
using bms::CsvColumns;
using bms::CsvDataSource;
using bms::DataStatus;
using testsupport::TempFile;

namespace {

constexpr float kTol = 0.0001f;

// Colunas do formato "V,I,T,Time" usado na maioria dos testes.
CsvColumns vitTime() {
    CsvColumns c;
    c.voltage         = 0;
    c.current         = 1;
    c.temperature     = 2;
    c.time            = 3;
    c.time_in_seconds = true;
    return c;
}

}  // namespace

TEST(CsvDataSource, ReadsRowsSkippingTheHeader) {
    TempFile f("csv_basic");
    f.write("V,I,T,Time\n"
            "4.2,0.5,25.0,0.0\n"
            "3.9,-1.0,26.5,9.36\n");
    CsvDataSource csv(f.path(), ',', vitTime());
    BatteryTelemetry s{};

    ASSERT_EQ(csv.read(s), DataStatus::Ok);
    EXPECT_NEAR(s.voltage_v, 4.2f, kTol);
    EXPECT_NEAR(s.current_a, 0.5f, kTol);
    EXPECT_NEAR(s.temperature_c, 25.0f, kTol);
    EXPECT_EQ(s.timestamp_ms, 0u);

    ASSERT_EQ(csv.read(s), DataStatus::Ok);
    EXPECT_NEAR(s.voltage_v, 3.9f, kTol);
    EXPECT_NEAR(s.current_a, -1.0f, kTol);     // corrente negativa (descarga) é preservada
    EXPECT_NEAR(s.temperature_c, 26.5f, kTol);
}

TEST(CsvDataSource, ConvertsTimeFromSecondsToMilliseconds) {
    TempFile f("csv_time_s");
    f.write("V,I,T,Time\n4.0,0,25,9.36\n");
    CsvDataSource csv(f.path(), ',', vitTime());
    BatteryTelemetry s{};

    ASSERT_EQ(csv.read(s), DataStatus::Ok);
    EXPECT_EQ(s.timestamp_ms, 9360u);
}

TEST(CsvDataSource, RoundsTheTimeInsteadOfTruncating) {
    // Em ponto flutuante, 1.001 * 1000 dá 1000.9999999999999. Truncar
    // devolveria 1000 ms; o correto é 1001 ms.
    TempFile f("csv_round");
    f.write("V,I,T,Time\n4.0,0,25,1.001\n");
    CsvDataSource csv(f.path(), ',', vitTime());
    BatteryTelemetry s{};

    ASSERT_EQ(csv.read(s), DataStatus::Ok);
    EXPECT_EQ(s.timestamp_ms, 1001u);
}

TEST(CsvDataSource, KeepsTimeAsIsWhenAlreadyInMilliseconds) {
    TempFile f("csv_time_ms");
    f.write("V,I,T,Time\n4.0,0,25,1500\n");
    CsvColumns cols = vitTime();
    cols.time_in_seconds = false;
    CsvDataSource csv(f.path(), ',', cols);
    BatteryTelemetry s{};

    ASSERT_EQ(csv.read(s), DataStatus::Ok);
    EXPECT_EQ(s.timestamp_ms, 1500u);
}

TEST(CsvDataSource, UsesTheConfiguredColumnOrder) {
    // Layout parecido com o da NASA: o tempo é a ÚLTIMA coluna e há colunas ignoradas.
    TempFile f("csv_cols");
    f.write("Vm,Im,Tm,Iload,Vload,Time\n"
            "4.1,0.7,30.0,1.0,4.2,2.0\n");
    CsvColumns cols;
    cols.voltage = 0; cols.current = 1; cols.temperature = 2; cols.time = 5;
    CsvDataSource csv(f.path(), ',', cols);
    BatteryTelemetry s{};

    ASSERT_EQ(csv.read(s), DataStatus::Ok);
    EXPECT_NEAR(s.voltage_v, 4.1f, kTol);
    EXPECT_NEAR(s.current_a, 0.7f, kTol);
    EXPECT_NEAR(s.temperature_c, 30.0f, kTol);
    EXPECT_EQ(s.timestamp_ms, 2000u);
}

TEST(CsvDataSource, AcceptsAnotherDelimiter) {
    TempFile f("csv_semicolon");
    f.write("V;I;T;Time\n4.1;0.7;30.0;2.0\n");
    CsvDataSource csv(f.path(), ';', vitTime());
    BatteryTelemetry s{};

    ASSERT_EQ(csv.read(s), DataStatus::Ok);
    EXPECT_NEAR(s.voltage_v, 4.1f, kTol);
    EXPECT_EQ(s.timestamp_ms, 2000u);
}

TEST(CsvDataSource, ReturnsEndOfDataAfterTheLastRowAndStaysThere) {
    TempFile f("csv_eod");
    f.write("V,I,T,Time\n4.0,0,25,0\n");
    CsvDataSource csv(f.path(), ',', vitTime());
    BatteryTelemetry s{};

    ASSERT_EQ(csv.read(s), DataStatus::Ok);
    EXPECT_EQ(csv.read(s), DataStatus::EndOfData);
    EXPECT_EQ(csv.read(s), DataStatus::EndOfData);   // chamar de novo não muda
}

TEST(CsvDataSource, HeaderOnlyFileIsEndOfData) {
    TempFile f("csv_header_only");
    f.write("V,I,T,Time\n");
    CsvDataSource csv(f.path(), ',', vitTime());
    BatteryTelemetry s{};

    EXPECT_EQ(csv.read(s), DataStatus::EndOfData);
}

TEST(CsvDataSource, EmptyFileIsEndOfData) {
    TempFile f("csv_empty");
    f.write("");
    CsvDataSource csv(f.path(), ',', vitTime());
    BatteryTelemetry s{};

    EXPECT_EQ(csv.read(s), DataStatus::EndOfData);
}

TEST(CsvDataSource, MissingFileReturnsError) {
    TempFile f("csv_missing");          // o arquivo NÃO é criado
    CsvDataSource csv(f.path(), ',', vitTime());
    BatteryTelemetry s{};

    EXPECT_EQ(csv.read(s), DataStatus::Error);
}

TEST(CsvDataSource, NonNumericFieldReturnsError) {
    TempFile f("csv_nan");
    f.write("V,I,T,Time\nabc,0.5,25.0,0.0\n");
    CsvDataSource csv(f.path(), ',', vitTime());
    BatteryTelemetry s{};

    EXPECT_EQ(csv.read(s), DataStatus::Error);
}

TEST(CsvDataSource, RowWithTooFewColumnsReturnsError) {
    TempFile f("csv_short");
    f.write("V,I,T,Time\n4.0,0.5\n");
    CsvDataSource csv(f.path(), ',', vitTime());
    BatteryTelemetry s{};

    EXPECT_EQ(csv.read(s), DataStatus::Error);
}

TEST(CsvDataSource, SkipsBlankLinesAndHandlesWindowsLineEndings) {
    TempFile f("csv_crlf");
    f.write("V,I,T,Time\r\n"
            "4.0,0.5,25.0,1.0\r\n"
            "\r\n"
            "3.8,0.5,25.0,2.0\r\n");
    CsvDataSource csv(f.path(), ',', vitTime());
    BatteryTelemetry s{};

    ASSERT_EQ(csv.read(s), DataStatus::Ok);
    EXPECT_EQ(s.timestamp_ms, 1000u);
    ASSERT_EQ(csv.read(s), DataStatus::Ok);       // a linha vazia não vira erro
    EXPECT_NEAR(s.voltage_v, 3.8f, kTol);
    EXPECT_NEAR(s.temperature_c, 25.0f, kTol);    // o '\r' não atrapalha o último campo
    EXPECT_EQ(s.timestamp_ms, 2000u);
}

TEST(CsvDataSource, ResetRestartsFromTheFirstRow) {
    TempFile f("csv_reset");
    f.write("V,I,T,Time\n4.0,0,25,1\n3.0,0,25,2\n");
    CsvDataSource csv(f.path(), ',', vitTime());
    BatteryTelemetry s{};

    ASSERT_EQ(csv.read(s), DataStatus::Ok);
    ASSERT_EQ(csv.read(s), DataStatus::Ok);
    ASSERT_EQ(csv.read(s), DataStatus::EndOfData);

    csv.reset();

    ASSERT_EQ(csv.read(s), DataStatus::Ok);       // volta a ler, pulando o cabeçalho de novo
    EXPECT_NEAR(s.voltage_v, 4.0f, kTol);
    EXPECT_EQ(s.timestamp_ms, 1000u);
}