#pragma once

#include <string>
#include <vector>
#include <cstdint>

class Encoder {
public:
    explicit Encoder(const std::string& input);

    bool ok() const;
    const std::string& error() const;
    const std::vector<std::vector<bool>>& matrix() const;

private:
    static constexpr int SIZE = 21; // QR Version 1
    std::vector<std::vector<bool>> modules;
    std::vector<std::vector<bool>> isFunction;
    std::string errorMessage;

    void initFunctionPatterns();
    void drawFinder(int x, int y);
    void drawTimingPatterns();
    void drawDarkModule();
    void reserveFormatInfo();

    std::vector<uint8_t> makeDataCodewords(const std::string& input);
    std::vector<uint8_t> makeEccCodewords(const std::vector<uint8_t>& data);
    std::vector<bool> codewordsToBits(const std::vector<uint8_t>& data, const std::vector<uint8_t>& ecc);

    void drawData(const std::vector<bool>& dataBits, int mask);
    bool maskBit(int mask, int x, int y) const;
    int penaltyScore() const;

    void drawFormatBits(int mask);
    int formatBits(int mask) const;

    static uint8_t gfMul(uint8_t x, uint8_t y);
};
