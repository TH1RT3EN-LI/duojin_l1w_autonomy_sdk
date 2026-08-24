#include <Arduino.h>

#include <cstdio>

namespace {

constexpr int K1_RELAY = D0;
constexpr int K2_RELAY = D1;

// Keep the existing electrical behavior: HIGH energizes the relay.
constexpr int RELAY_ON = HIGH;
constexpr int RELAY_OFF = LOW;
constexpr unsigned long PULSE_DURATION_MS = 200;

constexpr size_t LINE_CAPACITY = 64;
char lineBuffer[LINE_CAPACITY] = {};
size_t lineLength = 0;

void pulseRelay(int pin)
{
    digitalWrite(pin, RELAY_ON);
    delay(PULSE_DURATION_MS);
    digitalWrite(pin, RELAY_OFF);
}

void acknowledge(unsigned long sequence, char command)
{
    Serial.print("ACK ");
    Serial.print(sequence);
    Serial.print(' ');
    Serial.println(command);
}

void reject(unsigned long sequence, const char *reason)
{
    Serial.print("ERR ");
    Serial.print(sequence);
    Serial.print(' ');
    Serial.println(reason);
}

void processLine(const char *line)
{
    unsigned long sequence = 0;
    char command = '\0';
    char trailing = '\0';
    if (std::sscanf(line, "SET %lu %c %c", &sequence, &command, &trailing) != 2
        || sequence == 0) {
        reject(0, "bad_command");
        return;
    }

    if (command == 'w')
        command = 'W';
    else if (command == 's')
        command = 'S';

    if (command == 'W') {
        pulseRelay(K1_RELAY);
    } else if (command == 'S') {
        pulseRelay(K2_RELAY);
    } else {
        reject(sequence, "bad_relay");
        return;
    }

    // ACK only after the 200 ms pulse has completed and the relay is released.
    acknowledge(sequence, command);
}

} // namespace

void setup()
{
    Serial.begin(115200);

    pinMode(K1_RELAY, OUTPUT);
    pinMode(K2_RELAY, OUTPUT);
    digitalWrite(K1_RELAY, RELAY_OFF);
    digitalWrite(K2_RELAY, RELAY_OFF);

    delay(500);
    Serial.println("READY valve-relay-v1");
}

void loop()
{
    while (Serial.available() > 0) {
        const char character = static_cast<char>(Serial.read());
        if (character == '\r')
            continue;
        if (character == '\n') {
            if (lineLength > 0) {
                lineBuffer[lineLength] = '\0';
                processLine(lineBuffer);
                lineLength = 0;
            }
            continue;
        }
        if (lineLength + 1 >= LINE_CAPACITY) {
            lineLength = 0;
            reject(0, "line_too_long");
            continue;
        }
        lineBuffer[lineLength++] = character;
    }
}

