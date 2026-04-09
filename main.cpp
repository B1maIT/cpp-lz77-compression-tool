#include <iostream>
#include <fstream>
#include <vector>
#include <string>
#include <cstdint>
#include <limits>
#include <stdexcept>
#include <algorithm>

#ifdef _WIN32
#include <sys/stat.h>
#else
#include <sys/stat.h>
#endif

struct LZ77Tuple {
    int offset;
    int length;
    char nextChar;

    LZ77Tuple(int o = 0, int l = 0, char c = '\0')
        : offset(o), length(l), nextChar(c) {}
};

// ======== Deklaracje funkcji ========
bool fileExists(const std::string& filepath);
std::string readFileBinary(const std::string& filepath);
void writeDecodedFile(const std::string& filepath, const std::string& data);

std::vector<LZ77Tuple> encodeLZ77(const std::string& input, int searchBufferSize, int lookaheadBufferSize);
std::string decodeLZ77(const std::vector<LZ77Tuple>& encoded);

void writeEncodedFile(const std::string& filepath, const std::vector<LZ77Tuple>& encoded);
std::vector<LZ77Tuple> readEncodedFile(const std::string& filepath);

uint32_t calculateCRC32(const std::string& data);
uint32_t calculateCRC32(const std::vector<LZ77Tuple>& encoded);

double calculateCompressionRatio(const std::string& original, const std::vector<LZ77Tuple>& encoded);
double calculateSpaceSavingsPercent(const std::string& original, const std::vector<LZ77Tuple>& encoded);

// ======== Sprawdzenie istnienia pliku ========
bool fileExists(const std::string& filepath) {
    struct stat buffer;
    return stat(filepath.c_str(), &buffer) == 0;
}

// ======== Odczyt pliku binarnie ========
std::string readFileBinary(const std::string& filepath) {
    std::ifstream file(filepath, std::ios::binary);
    if (!file.is_open()) {
        throw std::runtime_error("Nie mozna otworzyc pliku: " + filepath);
    }

    return std::string(
        (std::istreambuf_iterator<char>(file)),
        std::istreambuf_iterator<char>()
    );
}

// ======== Zapis zdekodowanego pliku ========
void writeDecodedFile(const std::string& filepath, const std::string& data) {
    std::ofstream file(filepath, std::ios::binary);
    if (!file.is_open()) {
        throw std::runtime_error("Nie mozna zapisac pliku: " + filepath);
    }

    file.write(data.data(), static_cast<std::streamsize>(data.size()));
    if (!file) {
        throw std::runtime_error("Blad podczas zapisu pliku: " + filepath);
    }
}

// ======== CRC32 dla stringa ========
uint32_t calculateCRC32(const std::string& data) {
    uint32_t crc = 0xFFFFFFFFu;

    for (unsigned char byte : data) {
        crc ^= byte;
        for (int i = 0; i < 8; ++i) {
            if (crc & 1u) {
                crc = (crc >> 1) ^ 0xEDB88320u;
            } else {
                crc >>= 1;
            }
        }
    }

    return ~crc;
}

// ======== CRC32 dla zakodowanych danych ========
uint32_t calculateCRC32(const std::vector<LZ77Tuple>& encoded) {
    std::string raw;
    raw.reserve(encoded.size() * (sizeof(int) * 2 + sizeof(char)));

    for (const auto& tuple : encoded) {
        raw.append(reinterpret_cast<const char*>(&tuple.offset), sizeof(tuple.offset));
        raw.append(reinterpret_cast<const char*>(&tuple.length), sizeof(tuple.length));
        raw.push_back(tuple.nextChar);
    }

    return calculateCRC32(raw);
}

// ======== Kodowanie LZ77 ========
std::vector<LZ77Tuple> encodeLZ77(const std::string& input, int searchBufferSize, int lookaheadBufferSize) {
    if (searchBufferSize <= 0 || lookaheadBufferSize <= 0) {
        throw std::runtime_error("Rozmiary buforow musza byc wieksze od 0");
    }

    std::vector<LZ77Tuple> encoded;
    const int inputSize = static_cast<int>(input.size());

    int i = 0;
    while (i < inputSize) {
        int bestOffset = 0;
        int bestLength = 0;

        int searchStart = std::max(0, i - searchBufferSize);

        for (int j = searchStart; j < i; ++j) {
            int k = 0;

            while (
                k < lookaheadBufferSize &&
                i + k < inputSize &&
                j + k < inputSize &&
                input[j + k] == input[i + k]
            ) {
                ++k;
            }

            if (k > bestLength) {
                bestLength = k;
                bestOffset = i - j;
            }
        }

        char nextChar;
        if (bestLength > 0) {
            if (i + bestLength < inputSize) {
                nextChar = input[i + bestLength];
            } else {
                nextChar = '\0';
            }
        } else {
            nextChar = input[i];
        }

        encoded.emplace_back(bestOffset, bestLength, nextChar);

        if (bestLength > 0) {
            i += bestLength + 1;
        } else {
            i += 1;
        }
    }

    return encoded;
}

// ======== Dekodowanie LZ77 ========
std::string decodeLZ77(const std::vector<LZ77Tuple>& encoded) {
    std::string decoded;

    for (const auto& tuple : encoded) {
        if (tuple.offset < 0 || tuple.length < 0) {
            throw std::runtime_error("Niepoprawne dane: ujemny offset lub length");
        }

        if (tuple.length > 0) {
            if (tuple.offset <= 0 || tuple.offset > static_cast<int>(decoded.size())) {
                throw std::runtime_error("Niepoprawne dane: offset poza zakresem");
            }

            int start = static_cast<int>(decoded.size()) - tuple.offset;

            for (int i = 0; i < tuple.length; ++i) {
                if (start + i < 0 || start + i >= static_cast<int>(decoded.size())) {
                    throw std::runtime_error("Niepoprawne dane podczas dekodowania");
                }
                decoded.push_back(decoded[start + i]);
            }
        }

        if (tuple.nextChar != '\0') {
            decoded.push_back(tuple.nextChar);
        }
    }

    return decoded;
}

// ======== Zapis zakodowanego pliku ========
void writeEncodedFile(const std::string& filepath, const std::vector<LZ77Tuple>& encoded) {
    std::ofstream file(filepath, std::ios::binary);
    if (!file.is_open()) {
        throw std::runtime_error("Nie mozna zapisac pliku: " + filepath);
    }

    uint32_t crc = calculateCRC32(encoded);

    file.write(reinterpret_cast<const char*>(&crc), sizeof(crc));

    for (const auto& tuple : encoded) {
        file.write(reinterpret_cast<const char*>(&tuple.offset), sizeof(tuple.offset));
        file.write(reinterpret_cast<const char*>(&tuple.length), sizeof(tuple.length));
        file.write(reinterpret_cast<const char*>(&tuple.nextChar), sizeof(tuple.nextChar));
    }

    if (!file) {
        throw std::runtime_error("Blad podczas zapisu pliku zakodowanego");
    }
}

// ======== Odczyt zakodowanego pliku ========
std::vector<LZ77Tuple> readEncodedFile(const std::string& filepath) {
    std::ifstream file(filepath, std::ios::binary);
    if (!file.is_open()) {
        throw std::runtime_error("Nie mozna otworzyc pliku: " + filepath);
    }

    uint32_t storedCRC = 0;
    file.read(reinterpret_cast<char*>(&storedCRC), sizeof(storedCRC));

    if (!file) {
        throw std::runtime_error("Nie mozna odczytac CRC z pliku");
    }

    std::vector<LZ77Tuple> encoded;

    while (true) {
        int offset;
        int length;
        char nextChar;

        file.read(reinterpret_cast<char*>(&offset), sizeof(offset));
        if (file.eof()) {
            break;
        }
        if (!file) {
            throw std::runtime_error("Blad odczytu offset");
        }

        file.read(reinterpret_cast<char*>(&length), sizeof(length));
        if (!file) {
            throw std::runtime_error("Blad odczytu length");
        }

        file.read(reinterpret_cast<char*>(&nextChar), sizeof(nextChar));
        if (!file) {
            throw std::runtime_error("Blad odczytu nextChar");
        }

        encoded.emplace_back(offset, length, nextChar);
    }

    uint32_t calculatedCRC = calculateCRC32(encoded);
    if (calculatedCRC != storedCRC) {
        throw std::runtime_error("Blad CRC32: plik moze byc uszkodzony");
    }

    return encoded;
}

// ======== Wspolczynnik kompresji ========
double calculateCompressionRatio(const std::string& original, const std::vector<LZ77Tuple>& encoded) {
    const size_t originalSize = original.size();
    if (originalSize == 0) {
        return 0.0;
    }

    const size_t encodedSize = sizeof(uint32_t) + encoded.size() * (sizeof(int) + sizeof(int) + sizeof(char));
    return static_cast<double>(encodedSize) / static_cast<double>(originalSize);
}

// ======== Procent oszczednosci miejsca ========
double calculateSpaceSavingsPercent(const std::string& original, const std::vector<LZ77Tuple>& encoded) {
    const size_t originalSize = original.size();
    if (originalSize == 0) {
        return 0.0;
    }

    const size_t encodedSize = sizeof(uint32_t) + encoded.size() * (sizeof(int) + sizeof(int) + sizeof(char));
    return 100.0 * (1.0 - static_cast<double>(encodedSize) / static_cast<double>(originalSize));
}

// ======== main ========
int main() {
    try {
        std::string filepath;
        std::cout << "Podaj sciezke do pliku do kompresji: ";
        std::getline(std::cin, filepath);

        if (!fileExists(filepath)) {
            throw std::runtime_error("Plik nie istnieje: " + filepath);
        }

        std::string fileContent = readFileBinary(filepath);

        int searchBufferSize;
        int lookaheadBufferSize;

        std::cout << "Podaj rozmiar okna wyszukiwania: ";
        std::cin >> searchBufferSize;

        std::cout << "Podaj rozmiar bufora podgladu: ";
        std::cin >> lookaheadBufferSize;

        std::cin.ignore(std::numeric_limits<std::streamsize>::max(), '\n');

        std::vector<LZ77Tuple> encoded = encodeLZ77(fileContent, searchBufferSize, lookaheadBufferSize);

        std::string encodedPath = "wy.bin";
        writeEncodedFile(encodedPath, encoded);

        double ratio = calculateCompressionRatio(fileContent, encoded);
        double savings = calculateSpaceSavingsPercent(fileContent, encoded);

        std::cout << "\nPlik zostal skompresowany i zapisany jako: " << encodedPath << "\n";
        std::cout << "Liczba trojek LZ77: " << encoded.size() << "\n";
        std::cout << "Stosunek rozmiaru skompresowanego do oryginalnego: " << ratio << "\n";
        std::cout << "Oszczednosc miejsca: " << savings << "%\n";

        std::cout << "\nNacisnij klawisz '1' i Enter, aby zweryfikowac CRC i zdekodowac plik: ";

        char userInput;
        do {
            std::cin >> userInput;
            std::cin.ignore(std::numeric_limits<std::streamsize>::max(), '\n');

            if (userInput != '1') {
                std::cout << "Prosze nacisnac '1', aby kontynuowac: ";
            }
        } while (userInput != '1');

        std::vector<LZ77Tuple> loadedEncoded = readEncodedFile(encodedPath);
        std::string decodedContent = decodeLZ77(loadedEncoded);

        std::string decodedPath = "wydekod.bin";
        writeDecodedFile(decodedPath, decodedContent);

        std::cout << "\nWeryfikacja CRC32 poprawna.\n";
        std::cout << "Zdekodowany plik zostal zapisany jako: " << decodedPath << "\n";

        if (decodedContent == fileContent) {
            std::cout << "Dekodowanie poprawne: zdekodowany plik jest identyczny z oryginalem.\n";
        } else {
            std::cout << "Uwaga: zdekodowany plik rozni sie od oryginalu.\n";
        }
    }
    catch (const std::exception& e) {
        std::cerr << "Blad: " << e.what() << "\n";
        return 1;
    }

    return 0;
}