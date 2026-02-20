#include "pch.h"
#include "Encoder.h"

#include <algorithm>
#include <array>

Encoder::Encoder(const std::string& input)
    : modules(SIZE, std::vector<bool>(SIZE, false)),
      isFunction(SIZE, std::vector<bool>(SIZE, false)) {

    if (input.size() > 17) {
        errorMessage = "Version 1-L supports up to 17 bytes in byte mode.";
        return;
    }

    initFunctionPatterns();

    std::vector<uint8_t> data = makeDataCodewords(input);
    std::vector<uint8_t> ecc = makeEccCodewords(data);
    std::vector<bool> bits = codewordsToBits(data, ecc);

    int bestMask = 0;
    int bestPenalty = 1 << 30;
    std::vector<std::vector<bool>> bestMatrix;

    for (int mask = 0; mask < 8; ++mask) {
        auto saved = modules;
        drawData(bits, mask);
        drawFormatBits(mask);

        int score = penaltyScore();
        if (score < bestPenalty) {
            bestPenalty = score;
            bestMask = mask;
            bestMatrix = modules;
        }
        modules = saved;
    }

    modules = bestMatrix;
    drawFormatBits(bestMask);
}

bool Encoder::ok() const {
    return errorMessage.empty();
}

const std::string& Encoder::error() const {
    return errorMessage;
}

const std::vector<std::vector<bool>>& Encoder::matrix() const {
    return modules;
}

void Encoder::initFunctionPatterns() {
    drawFinder(0, 0);
    drawFinder(SIZE - 7, 0);
    drawFinder(0, SIZE - 7);

    drawTimingPatterns();
    drawDarkModule();
    reserveFormatInfo();
}

void Encoder::drawFinder(int x, int y) {
    for (int dy = -1; dy <= 7; ++dy) {
        for (int dx = -1; dx <= 7; ++dx) {
            int xx = x + dx;
            int yy = y + dy;
            if (xx < 0 || xx >= SIZE || yy < 0 || yy >= SIZE) {
                continue;
            }

            bool on = (dx >= 0 && dx <= 6 && dy >= 0 && dy <= 6 &&
                (dx == 0 || dx == 6 || dy == 0 || dy == 6 ||
                    (dx >= 2 && dx <= 4 && dy >= 2 && dy <= 4)));

            modules[yy][xx] = on;
            isFunction[yy][xx] = true;
        }
    }
}

void Encoder::drawTimingPatterns() {
    for (int i = 8; i < SIZE - 8; ++i) {
        bool bit = (i % 2 == 0);
        modules[6][i] = bit;
        modules[i][6] = bit;
        isFunction[6][i] = true;
        isFunction[i][6] = true;
    }
}

void Encoder::drawDarkModule() {
    modules[8][13] = true;
    isFunction[8][13] = true;
}

void Encoder::reserveFormatInfo() {
    for (int i = 0; i < 9; ++i) {
        if (i != 6) {
            isFunction[8][i] = true;
            isFunction[i][8] = true;
        }
    }
    for (int i = 0; i < 8; ++i) {
        isFunction[8][SIZE - 1 - i] = true;
        isFunction[SIZE - 1 - i][8] = true;
    }
}

std::vector<uint8_t> Encoder::makeDataCodewords(const std::string& input) {
    std::vector<bool> bits;
    auto appendBits = [&bits](int val, int len) {
        for (int i = len - 1; i >= 0; --i) {
            bits.push_back(((val >> i) & 1) != 0);
        }
    };

    appendBits(0b0100, 4); // byte mode
    appendBits(static_cast<int>(input.size()), 8);
    for (unsigned char c : input) {
        appendBits(c, 8);
    }

    int dataCapacityBits = 19 * 8;
    int terminator = std::min(4, dataCapacityBits - static_cast<int>(bits.size()));
    appendBits(0, terminator);

    while (bits.size() % 8 != 0) {
        bits.push_back(false);
    }

    std::vector<uint8_t> codewords;
    for (size_t i = 0; i < bits.size(); i += 8) {
        uint8_t value = 0;
        for (int j = 0; j < 8; ++j) {
            value = static_cast<uint8_t>((value << 1) | (bits[i + j] ? 1 : 0));
        }
        codewords.push_back(value);
    }

    bool toggle = true;
    while (codewords.size() < 19) {
        codewords.push_back(toggle ? 0xEC : 0x11);
        toggle = !toggle;
    }

    return codewords;
}

std::vector<uint8_t> Encoder::makeEccCodewords(const std::vector<uint8_t>& data) {
    static const std::array<uint8_t, 7> generator = { 87, 229, 146, 149, 238, 102, 21 };
    std::vector<uint8_t> rem(7, 0);

    for (uint8_t b : data) {
        uint8_t factor = b ^ rem[0];
        for (int i = 0; i < 6; ++i) {
            rem[i] = rem[i + 1];
        }
        rem[6] = 0;

        for (int i = 0; i < 7; ++i) {
            rem[i] ^= gfMul(generator[i], factor);
        }
    }

    return rem;
}

std::vector<bool> Encoder::codewordsToBits(const std::vector<uint8_t>& data, const std::vector<uint8_t>& ecc) {
    std::vector<bool> bits;
    bits.reserve((data.size() + ecc.size()) * 8);

    auto pushByte = [&bits](uint8_t b) {
        for (int i = 7; i >= 0; --i) {
            bits.push_back(((b >> i) & 1) != 0);
        }
    };

    for (uint8_t b : data) pushByte(b);
    for (uint8_t b : ecc) pushByte(b);

    return bits;
}

void Encoder::drawData(const std::vector<bool>& dataBits, int mask) {
    int bitIndex = 0;
    int row = SIZE - 1;
    int dir = -1;

    for (int col = SIZE - 1; col > 0; col -= 2) {
        if (col == 6) col--;

        for (;;) {
            for (int c = 0; c < 2; ++c) {
                int x = col - c;
                int y = row;
                if (!isFunction[y][x]) {
                    bool bit = false;
                    if (bitIndex < static_cast<int>(dataBits.size())) {
                        bit = dataBits[bitIndex++];
                    }
                    if (maskBit(mask, x, y)) {
                        bit = !bit;
                    }
                    modules[y][x] = bit;
                }
            }

            row += dir;
            if (row < 0 || row >= SIZE) {
                row -= dir;
                dir = -dir;
                break;
            }
        }
    }
}

bool Encoder::maskBit(int mask, int x, int y) const {
    switch (mask) {
    case 0: return ((x + y) % 2) == 0;
    case 1: return (y % 2) == 0;
    case 2: return (x % 3) == 0;
    case 3: return ((x + y) % 3) == 0;
    case 4: return (((y / 2) + (x / 3)) % 2) == 0;
    case 5: return (((x * y) % 2) + ((x * y) % 3)) == 0;
    case 6: return ((((x * y) % 2) + ((x * y) % 3)) % 2) == 0;
    case 7: return ((((x + y) % 2) + ((x * y) % 3)) % 2) == 0;
    default: return false;
    }
}

int Encoder::penaltyScore() const {
    int score = 0;

    for (int y = 0; y < SIZE; ++y) {
        int runColor = modules[y][0] ? 1 : 0;
        int runLen = 1;
        for (int x = 1; x < SIZE; ++x) {
            int color = modules[y][x] ? 1 : 0;
            if (color == runColor) {
                runLen++;
                if (runLen == 5) score += 3;
                else if (runLen > 5) score += 1;
            }
            else {
                runColor = color;
                runLen = 1;
            }
        }
    }

    for (int x = 0; x < SIZE; ++x) {
        int runColor = modules[0][x] ? 1 : 0;
        int runLen = 1;
        for (int y = 1; y < SIZE; ++y) {
            int color = modules[y][x] ? 1 : 0;
            if (color == runColor) {
                runLen++;
                if (runLen == 5) score += 3;
                else if (runLen > 5) score += 1;
            }
            else {
                runColor = color;
                runLen = 1;
            }
        }
    }

    for (int y = 0; y < SIZE - 1; ++y) {
        for (int x = 0; x < SIZE - 1; ++x) {
            bool c = modules[y][x];
            if (modules[y][x + 1] == c && modules[y + 1][x] == c && modules[y + 1][x + 1] == c) {
                score += 3;
            }
        }
    }

    auto hasPattern = [](const std::vector<bool>& line, int idx) {
        if (idx + 10 >= static_cast<int>(line.size())) return false;
        static const bool p[11] = { true,false,true,true,true,false,true,false,false,false,false };
        static const bool q[11] = { false,false,false,false,true,false,true,true,true,false,true };
        bool matchP = true;
        bool matchQ = true;
        for (int i = 0; i < 11; ++i) {
            matchP &= (line[idx + i] == p[i]);
            matchQ &= (line[idx + i] == q[i]);
        }
        return matchP || matchQ;
    };

    for (int y = 0; y < SIZE; ++y) {
        std::vector<bool> line = modules[y];
        for (int i = 0; i + 10 < SIZE; ++i) {
            if (hasPattern(line, i)) score += 40;
        }
    }

    for (int x = 0; x < SIZE; ++x) {
        std::vector<bool> line(SIZE);
        for (int y = 0; y < SIZE; ++y) line[y] = modules[y][x];
        for (int i = 0; i + 10 < SIZE; ++i) {
            if (hasPattern(line, i)) score += 40;
        }
    }

    int dark = 0;
    for (int y = 0; y < SIZE; ++y)
        for (int x = 0; x < SIZE; ++x)
            if (modules[y][x]) dark++;

    int percent = dark * 100 / (SIZE * SIZE);
    int prev5 = (percent / 5) * 5;
    int next5 = prev5 + 5;
    int lowPenalty = std::abs(prev5 - 50) / 5;
    int highPenalty = std::abs(next5 - 50) / 5;
    score += std::min(lowPenalty, highPenalty) * 10;

    return score;
}

void Encoder::drawFormatBits(int mask) {
    int bits = formatBits(mask);

    for (int i = 0; i <= 5; ++i) modules[8][i] = ((bits >> i) & 1) != 0;
    modules[8][7] = ((bits >> 6) & 1) != 0;
    modules[8][8] = ((bits >> 7) & 1) != 0;
    modules[7][8] = ((bits >> 8) & 1) != 0;
    for (int i = 9; i < 15; ++i) modules[14 - i][8] = ((bits >> i) & 1) != 0;

    for (int i = 0; i < 8; ++i) modules[SIZE - 1 - i][8] = ((bits >> i) & 1) != 0;
    for (int i = 8; i < 15; ++i) modules[8][SIZE - 15 + i] = ((bits >> i) & 1) != 0;

    modules[8][13] = true;
}

int Encoder::formatBits(int mask) const {
    int data = (1 << 3) | mask; // EC level L = 01
    int rem = data;
    for (int i = 0; i < 10; ++i) {
        rem <<= 1;
        if ((rem >> 10) & 1) {
            rem ^= 0x537;
        }
    }
    int bits = ((data << 10) | (rem & 0x3FF)) ^ 0x5412;
    return bits;
}

uint8_t Encoder::gfMul(uint8_t x, uint8_t y) {
    uint8_t z = 0;
    for (int i = 7; i >= 0; --i) {
        z = static_cast<uint8_t>((z << 1) ^ ((z & 0x80) ? 0x1D : 0));
        if (((y >> i) & 1) != 0) {
            z ^= x;
        }
    }
    return z;
}
