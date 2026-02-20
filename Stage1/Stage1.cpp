#include "pch.h"
#include <iostream>
#include <string>
#include <vector>

#include "Encoder.h"

static void printRowRle(const std::vector<bool>& row) {
    if (row.empty()) {
        std::cout << "w0\n";
        return;
    }

    bool current = row[0];
    int run = 1;

    std::cout << (current ? 'b' : 'w');

    for (size_t i = 1; i < row.size(); ++i) {
        if (row[i] == current) {
            run++;
        }
        else {
            std::cout << run;
            current = row[i];
            run = 1;
        }
    }

    std::cout << run << '\n';
}

int main(int argc, char* argv[]) {
    std::string input;

    if (argc >= 2) {
        input = argv[1];
        for (int i = 2; i < argc; ++i) {
            input += " ";
            input += argv[i];
        }
    }
    else {
        std::getline(std::cin, input);
    }

    Encoder qr(input);
    if (!qr.ok()) {
        std::cerr << "Error: " << qr.error() << '\n';
        return 1;
    }

    for (const auto& row : qr.matrix()) {
        printRowRle(row);
    }

    return 0;
}
