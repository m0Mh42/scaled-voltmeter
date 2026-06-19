#include <Arduino.h>
#include <EEPROM.h>
#include <math.h>
#include <ResponsiveAnalogRead.h>

// Module connection pins (Digital Pins)
#define DIO 5 // 2
#define CLK 4 // 3
#define STB 3 // 4
#define BTD 2 // 5
#define ANALOG_INPUT A0
#define ANALOG_FILTER_INPUT A1

#define BLINK_TIME_MS 500
#define BUTTON_TIME_MS 100

#define FREQUENCY 16000000        // Hz
#define DISPLAY_REFRESH_WAIT 2500 // us

#define ENTER 0b00000001
#define BACK 0b00000010
#define UP 0b00000100
#define DOWN 0b00001000

#define R1 2200
#define R2 1000

#define CODE_NUMBER 1000

// float R1 = 9660, R2 = 969; // 9790 971

typedef enum Modes
{
  DISPLAY_MODE,
  MENU_MODE,
  EDIT_MODE
} Modes;

typedef enum Items
{
  SCALE_ITEM,
  LOCK_ITEM,
  RANGE_ITEM,
  OFFSET_ITEM,
  CALIBRATION_ITEM,
  BACK_ITEM
} Items;

const uint8_t item_count = 6;

uint8_t mode = DISPLAY_MODE, menu_item = SCALE_ITEM, cursor_pos = 0;

uint16_t output_scale = 1000;
uint16_t code_number = 0;
uint8_t input_range = 10;
// uint16_t set_value = 1000;
float voltage_offset = 0;
float calibration_coefficient = 1;
int16_t menu_temp_item = 0;

unsigned long time_enter = 0;
unsigned long blink_time = 0;
unsigned long button_time = 0;
bool blink = false;
bool enter_pressed = false;

uint8_t button_laststate = 0;

int analog_read[100];
int analog_noise[100];
float input_temp, input_temp_last, noise_temp, input_volt;
// float voltage_coefficient = 5 / 1024.0 / (float)(R2 / (float)(R1 + R2));
#define VOLTAGE_COEFFICIENT 0.0157671004

char up_display_buffer[9] = "        ", down_display_buffer[9] = "        ";

bool high_freq = false;
bool process_button = false;

ResponsiveAnalogRead analogInput(ANALOG_INPUT, true);
ResponsiveAnalogRead filterInput(ANALOG_FILTER_INPUT, true);

float mapfloat(float x, long in_min, long in_max, long out_min, long out_max)
{
  return (float)(x - in_min) * (float)(out_max - out_min) / (float)((float)(in_max - in_min) + out_min);
}

void SaveArguments()
{
  EEPROM.write(0x10, 0x42);
  EEPROM.write(0x20, input_range);
  EEPROM.write(0x21, (uint8_t)(output_scale >> 8));
  EEPROM.write(0x22, (uint8_t)(output_scale & 0xFF));
  EEPROM.write(0x23, (uint8_t)(voltage_offset * 100));
  EEPROM.put(0x24, calibration_coefficient);
}

void LoadArguments()
{
  uint8_t flag = EEPROM.read(0x10);
  if (flag != 0x42)
  {
    SaveArguments();
    return;
  }
  input_range = EEPROM.read(0x20);
  output_scale = EEPROM.read(0x21) << 8 | EEPROM.read(0x22);
  voltage_offset = EEPROM.read(0x23) / 100.0;
  EEPROM.get(0x24, calibration_coefficient);
  // uint32_t calibration_coefficient_byte = EEPROM.read(0x24) << 24 | EEPROM.read(0x25) << 16 | EEPROM.read(0x26) << 8 | EEPROM.read(0x27);
  // calibration_coefficient = *(float *)&calibration_coefficient_byte;
}

uint8_t DigitToSevenSegment(uint8_t digit)
{
  switch (digit)
  {
  case 0:
    return 0b00000011; // 0 0b11000000
  case 1:
    return 0b10011111; // 1 0b11111001
  case 2:
    return 0b00100101; // 2 0b10100100
  case 3:
    return 0b00001101; // 3 0b10110000
  case 4:
    return 0b10011001; // 4 0b10011001
  case 5:
    return 0b01001001; // 5 0b10010010
  case 6:
    return 0b01000001; // 6 0b10000010
  case 7:
    return 0b00011111; // 7 0b11111000
  case 8:
    return 0b00000001; // 8 0b10000000
  case 9:
    return 0b00001001; // 9 0b10010000
  default:
    return 0b11111111; // blank
  }
}

uint8_t CharToSevenSegment(uint8_t character)
{
  switch (character)
  {
  case '0':
    return 0b00000011;
  case '1':
    return 0b10011111;
  case '2':
    return 0b00100101;
  case '3':
    return 0b00001101;
  case '4':
    return 0b10011001;
  case '5':
    return 0b01001001;
  case '6':
    return 0b01000001;
  case '7':
    return 0b00011111;
  case '8':
    return 0b00000001;
  case '9':
    return 0b00001001;
  case ' ':
    return 0b11111111;
  case '-':
    return 0b11111101;
  case 'o':
    return 0b11000101;
  case 's':
    return 0b01001001;
  case 'c':
    return 0b11100101;
  case 'l':
    return 0b10011111;
  case '.':
    return 0b11111110;
  case 'r':
    return 0b11110101;
  case 'n':
    return 0b11010101;
  case 'g':
    return 0b00001001;
  case 'i':
    return 0b11011111;
  case 'm':
    return 0b11010111;
  case 'd':
    return 0b10000101;
  case 'p':
    return 0b00110001;
  case 'a':
    return 0b00010001;
  case 'f':
    return 0b01110001;
  case 't':
    return 0b11100001;
  case 'w':
    return 0b11000111;
  case '_':
    return 0b11101111;
  case 'e':
    return 0b01100001;
  case 'b':
    return 0b00000111;
  case 'k':
    return 0b00010101;
  default:
    return 0b11111111; // blank
  }
}

uint8_t DigitToChar(uint8_t digit)
{
  return 48 + (digit % 10);
}

void SerialPrintBinary(byte inByte)
{
  for (int b = 7; b >= 0; b--)
  {
    Serial.print(bitRead(inByte, b));
  }
  Serial.print("\n");
}

void SendByte(uint8_t data)
{
  // SerialPrintBinary(data);
  delayMicroseconds(50);
  digitalWrite(STB, LOW);
  for (int i = 0; i < 8; i++)
  {
    digitalWrite(CLK, LOW);
    digitalWrite(DIO, (data & 0x80));
    delayMicroseconds(500000 / FREQUENCY);
    digitalWrite(CLK, HIGH);
    delayMicroseconds(500000 / FREQUENCY);
    digitalWrite(CLK, LOW);
    data <<= 1;
  }
  digitalWrite(STB, HIGH);
  digitalWrite(CLK, LOW);
  digitalWrite(DIO, HIGH);
}

void SendString(const char *up_string, const char *down_string)
{
  size_t i = 0;
  size_t j = 0;
  while (j < 4)
  {
    if (up_string[i + 1] == '.')
    {
      SendByte(CharToSevenSegment(up_string[i]) & 0xFE);
      SendByte((0x08 >> j) ^ 0xFF);
      delayMicroseconds(DISPLAY_REFRESH_WAIT);
      i += 2;
      j++;
    }
    else
    {
      SendByte(CharToSevenSegment(up_string[i]));
      SendByte((0x08 >> j) ^ 0xFF);
      delayMicroseconds(DISPLAY_REFRESH_WAIT);
      i++;
      j++;
    }
  }
  i = 0;
  j = 0;
  while (j < 4)
  {
    if (down_string[i + 1] == '.')
    {
      SendByte(CharToSevenSegment(down_string[i]) & 0xFE);
      SendByte((0x80 >> j) ^ 0xFF);
      delayMicroseconds(DISPLAY_REFRESH_WAIT);
      i += 2;
      j++;
    }
    else
    {
      SendByte(CharToSevenSegment(down_string[i]));
      SendByte((0x80 >> j) ^ 0xFF);
      delayMicroseconds(DISPLAY_REFRESH_WAIT);
      i++;
      j++;
    }
  }
  strncpy(up_display_buffer, up_string, 8);
  strncpy(down_display_buffer, down_string, 8);
}

void RefreshDisplay()
{
  SendString(up_display_buffer, down_display_buffer);
}

void SendStringUp(const char *up_string)
{
  size_t i = 0;
  size_t j = 0;
  while (j < 4)
  {
    if (up_string[i + 1] == '.')
    {
      SendByte(CharToSevenSegment(up_string[i]) & 0xFE);
      SendByte((0x08 >> j) ^ 0xFF);
      delayMicroseconds(DISPLAY_REFRESH_WAIT);
      i += 2;
      j++;
    }
    else
    {

      SendByte(CharToSevenSegment(up_string[i]));
      SendByte((0x08 >> j) ^ 0xFF);
      delayMicroseconds(DISPLAY_REFRESH_WAIT);
      i++;
      j++;
    }
  }
  i = 0;
  j = 0;
  while (j < 4)
  {
    if (down_display_buffer[i + 1] == '.')
    {
      SendByte(CharToSevenSegment(down_display_buffer[i]) & 0xFE);
      SendByte((0x80 >> j) ^ 0xFF);
      delayMicroseconds(DISPLAY_REFRESH_WAIT);
      i += 2;
      j++;
    }
    else
    {
      SendByte(CharToSevenSegment(down_display_buffer[i]));
      SendByte((0x80 >> j) ^ 0xFF);
      delayMicroseconds(DISPLAY_REFRESH_WAIT);
      i++;
      j++;
    }
  }
  strncpy(up_display_buffer, up_string, 8);
}

void SendStringDown(const char *down_string)
{
  size_t i = 0;
  size_t j = 0;
  while (j < 4)
  {
    if (up_display_buffer[i + 1] == '.')
    {
      SendByte(CharToSevenSegment(up_display_buffer[i]) & 0xFE);
      SendByte((0x08 >> j) ^ 0xFF);
      delayMicroseconds(DISPLAY_REFRESH_WAIT);
      i += 2;
      j++;
    }
    else
    {
      SendByte(CharToSevenSegment(up_display_buffer[i]));
      SendByte((0x08 >> j) ^ 0xFF);
      delayMicroseconds(DISPLAY_REFRESH_WAIT);
      i++;
      j++;
    }
  }
  i = 0;
  j = 0;
  while (j < 4)
  {
    if (down_string[i + 1] == '.')
    {
      SendByte(CharToSevenSegment(down_string[i]) & 0xFE);
      SendByte((0x80 >> j) ^ 0xFF);
      delayMicroseconds(DISPLAY_REFRESH_WAIT);
      i += 2;
      j++;
    }
    else
    {
      SendByte(CharToSevenSegment(down_string[i]));
      SendByte((0x80 >> j) ^ 0xFF);
      delayMicroseconds(DISPLAY_REFRESH_WAIT);
      i++;
      j++;
    }
  }
  strncpy(down_display_buffer, down_string, 8);
}

void SendFloatUp(float val)
{
  char val_string[9];
  dtostrf(val, 5, 1, val_string);
  SendStringUp(val_string);
}

void SendFloatDown(float val)
{
  char val_string[9];
  dtostrf(val, 5, 1, val_string);
  SendStringDown(val_string);
}

void SendFloatDownPrecision(float val)
{
  char val_string[9];
  dtostrf(val, 5, 3, val_string);
  SendStringDown(val_string);
}

void SendFloats(float up, float down)
{
  SendFloatUp(up);
  SendFloatDown(down);
}

void SendNumberUp(int16_t val)
{
  strncpy(up_display_buffer, "        ", 8);
  int16_t val_copy = abs(val);
  size_t len = 4 - (val < 0 ? 1 : 0);
  for (size_t i = 0; i < 4; i++)
  {
    SendByte(DigitToSevenSegment(val_copy % 10));
    SendByte((0x01 << i) ^ 0xFF);
    delayMicroseconds(DISPLAY_REFRESH_WAIT);
    val_copy /= 10;
  }
  if (len == 3)
  {
    SendByte(CharToSevenSegment('-'));
    SendByte(0b11110111);
    delayMicroseconds(DISPLAY_REFRESH_WAIT);
    down_display_buffer[0] = '-';
  }

  val_copy = abs(val);
  for (size_t i = 0; i < len; i++)
  {
    up_display_buffer[3 - i] = DigitToChar(val_copy % 10);
    val_copy /= 10;
  }
  size_t i = 0;
  size_t j = 0;
  while (j < 4)
  {
    if (down_display_buffer[i + 1] == '.')
    {
      SendByte(CharToSevenSegment(down_display_buffer[i]) & 0xFE);
      SendByte((0x80 >> j) ^ 0xFF);
      delayMicroseconds(DISPLAY_REFRESH_WAIT);
      i += 2;
      j++;
    }
    else
    {
      SendByte(CharToSevenSegment(down_display_buffer[i]));
      SendByte((0x80 >> j) ^ 0xFF);
      delayMicroseconds(DISPLAY_REFRESH_WAIT);
      i++;
      j++;
    }
  }
}
void SendNumberDown(int16_t val)
{
  strncpy(down_display_buffer, "        ", 8);
  int16_t val_copy = abs(val);
  size_t len = 4 - (val < 0 ? 1 : 0);
  for (size_t i = 0; i < len; i++)
  {
    SendByte(DigitToSevenSegment(val_copy % 10));
    SendByte((0x10 << i) ^ 0xFF);
    delayMicroseconds(DISPLAY_REFRESH_WAIT);
    val_copy /= 10;
  }
  if (len == 3)
  {
    down_display_buffer[0] = '-';
    SendByte(CharToSevenSegment('-'));
    SendByte(0b11101111);
    delayMicroseconds(DISPLAY_REFRESH_WAIT);
  }
  val_copy = abs(val);
  for (size_t i = 0; i < len; i++)
  {
    down_display_buffer[3 - i] = DigitToChar(val_copy % 10);
    val_copy /= 10;
  }
  size_t i = 0;
  size_t j = 0;
  while (j < 4)
  {
    if (up_display_buffer[i + 1] == '.')
    {
      SendByte(CharToSevenSegment(up_display_buffer[i]) & 0xFE);
      SendByte((0x08 >> j) ^ 0xFF);
      delayMicroseconds(DISPLAY_REFRESH_WAIT);
      i += 2;
      j++;
    }
    else
    {
      SendByte(CharToSevenSegment(up_display_buffer[i]));
      SendByte((0x08 >> j) ^ 0xFF);
      delayMicroseconds(DISPLAY_REFRESH_WAIT);
      i++;
      j++;
    }
  }
}

void UpdateNumberDownBuffer(int16_t val)
{
  strncpy(down_display_buffer, "        ", 8);
  int16_t val_copy = abs(val);
  size_t len = 4 - (val < 0 ? 1 : 0);
  if (len == 3)
    down_display_buffer[0] = '-';
  val_copy = abs(val);
  for (size_t i = 0; i < len; i++)
  {
    down_display_buffer[3 - i] = DigitToChar(val_copy % 10);
    val_copy /= 10;
  }
}

void SendNumbers(uint16_t up, uint16_t down)
{
  SendNumberUp(up);
  SendNumberDown(down);
}

void UpdateSegmentUp(size_t index, char value)
{
  size_t i = 0;
  while (i < index)
  {
    if (up_display_buffer[i + 1] == '.')
    {
      i += 2;
    }
    else
    {
      i++;
    }
  }
  up_display_buffer[i] = value;
  SendStringUp(up_display_buffer);
}

void UpdateSegmentDown(size_t index, char value)
{
  size_t i = 0;
  while (i < index)
  {
    if (down_display_buffer[i + 1] == '.')
    {
      i += 2;
    }
    else
    {
      i++;
    }
  }
  down_display_buffer[i] = value;
  // SendStringDown(down_display_buffer);
}

uint8_t ReadButtons()
{
  uint8_t buttons = 0;
  for (size_t i = 0; i < 4; i++)
  {
    SendByte(0xFF);
    SendByte(0b11101111 << i);
    buttons = buttons | ((!digitalRead(BTD)) << i);
  }
  return buttons;
}

void updateDisplay()
{
  UpdateNumberDownBuffer(menu_temp_item);
  RefreshDisplay();
  blink_time = millis();
  blink = false;
}

int32_t TenthPow(uint8_t power)
{
  uint32_t val = 1;
  for (size_t i = 0; i < power; i++)
  {
    val *= 10;
  }
  return val;
}

void updateMenuTempItem(int direction)
{
  int16_t size = direction * TenthPow(cursor_pos);
  if ((menu_temp_item < 0 || menu_temp_item > 9999) && (menu_item % item_count != OFFSET_ITEM))
    menu_temp_item = 0;
  if ((menu_temp_item < -100 || menu_temp_item > 100) && (menu_item % item_count == OFFSET_ITEM))
    menu_temp_item = 0;
  if ((menu_temp_item + size < 0 || menu_temp_item + size > 9999) && (menu_item % item_count != OFFSET_ITEM))
    return;
  if ((menu_temp_item + size < -100 || menu_temp_item + size > 100) && (menu_item % item_count == OFFSET_ITEM))
    return;
  menu_temp_item += size;
  updateDisplay();
}

void enterEditMode()
{
  switch (menu_item % item_count)
  {
  case SCALE_ITEM:
    menu_temp_item = output_scale;
    break;
  case LOCK_ITEM:
    menu_temp_item = code_number;
    break;
  case RANGE_ITEM:
    menu_temp_item = input_range;
    break;
  case OFFSET_ITEM:
    menu_temp_item = voltage_offset * 100;
    break;
  case CALIBRATION_ITEM:
    menu_temp_item = calibration_coefficient * 1000.0;
    break;
  case BACK_ITEM:
    code_number = 0;
    mode = DISPLAY_MODE;
    return;
  }
  mode = EDIT_MODE;
  cursor_pos = 0;
  updateMenuTempItem(0);
}

void saveEditMode()
{
  switch (menu_item % item_count)
  {
  case SCALE_ITEM:
    output_scale = menu_temp_item;
    break;
  case LOCK_ITEM:
    code_number = menu_temp_item;
    break;
  case RANGE_ITEM:
    input_range = menu_temp_item;
    break;
  case OFFSET_ITEM:
    voltage_offset = menu_temp_item / 100.0;
    break;
  case CALIBRATION_ITEM:
    calibration_coefficient = menu_temp_item / 1000.0;
    break;
  }
  mode = MENU_MODE;
  SaveArguments();
}

void updateEditMode()
{
  if (menu_item % item_count != OFFSET_ITEM)
  {
    if (cursor_pos < 3)
    {
      cursor_pos++;
    }
    else
    {
      saveEditMode();
    }
  }
  else
  {
    if (cursor_pos < 2)
    {
      cursor_pos++;
    }
    else
    {
      saveEditMode();
    }
  }
}

void handleBackButton()
{
  if (mode == EDIT_MODE)
  {
    if (cursor_pos > 0)
    {
      cursor_pos--;
    }
    else
    {
      mode = MENU_MODE;
    }
  }
  else if (mode == MENU_MODE)
  {
    code_number = 0;
    mode = DISPLAY_MODE;
  }
}

void handleDownButton()
{
  if (mode == MENU_MODE && button_laststate != DOWN)
  {
    menu_item++;
    if (menu_item > item_count - 1 && code_number == CODE_NUMBER)
      menu_item = 0;
    else if (menu_item > 1 && code_number != CODE_NUMBER)
      menu_item = 0;
  }
  else if (mode == EDIT_MODE)
  {
    updateMenuTempItem(-1);
  }
}

void handleUpButton()
{
  if (mode == MENU_MODE && button_laststate != UP)
  {
    menu_item--;
    if (menu_item > item_count - 1 && code_number == 420)
      menu_item = item_count - 1;
    else if (menu_item > 1 && code_number != 420)
      menu_item = 1;
  }
  else if (mode == EDIT_MODE)
  {
    updateMenuTempItem(1);
  }
}

void handleEnterButton()
{
  if (mode == DISPLAY_MODE)
  {
    if (enter_pressed == false)
    {
      enter_pressed = true;
      time_enter = millis();
    }
    if (enter_pressed == true && millis() - time_enter > 3000)
    {
      mode = MENU_MODE;
      enter_pressed = false;
    }
  }
  else if (mode == MENU_MODE && ENTER != button_laststate)
  {
    enterEditMode();
  }
  else if (mode == EDIT_MODE && ENTER != button_laststate)
  {
    updateEditMode();
  }
}

void handleButtonPress(uint8_t buttons)
{
  // Serial.println(millis() - button_time);
  if (millis() - button_time > BUTTON_TIME_MS)
  {
    if (buttons == ENTER)
    {
      // Serial.println("button pressed");
      handleEnterButton();
    }
    else if (buttons == BACK && BACK != button_laststate)
    {
      handleBackButton();
    }
    else if (buttons == DOWN)
    {
      handleDownButton();
    }
    else if (buttons == UP)
    {
      handleUpButton();
    }
    if ((buttons & ENTER) != ENTER)
    {
      enter_pressed = false;
    }
    if (buttons != 0)
      button_time = millis();
    button_laststate = buttons;
  }
}

void handleEditModeDisplay()
{
  if (millis() - blink_time > BLINK_TIME_MS)
  {
    if (blink == false)
    {
      UpdateNumberDownBuffer(menu_temp_item);
      UpdateSegmentDown(3 - cursor_pos, '_');
      blink_time = millis();
      blink = true;
    }
    else
    {
      UpdateNumberDownBuffer(menu_temp_item);
      blink_time = millis();
      blink = false;
    }
  }
  RefreshDisplay();
}

void handleMenuDisplay()
{
  switch (menu_item % item_count)
  {
  case SCALE_ITEM:
    SendStringUp("o.scl");
    SendFloatDownPrecision(abs(output_scale));
    break;
  case LOCK_ITEM:
    SendStringUp("code");
    SendFloatDownPrecision(code_number);
    break;
  case RANGE_ITEM:
    SendStringUp("i.rng");
    SendFloatDownPrecision(input_range);
    break;
  case OFFSET_ITEM:
    SendStringUp("i.off");
    SendFloatDownPrecision(voltage_offset);
    break;
  case CALIBRATION_ITEM:
    SendStringUp("cal");
    SendFloatDownPrecision(calibration_coefficient);
    break;
  case BACK_ITEM:
    SendStringUp("back");
    SendFloatDownPrecision(0.0);
  }
}

void handleMainDisplay()
{
  input_temp = analogInput.getValue();
  input_volt = mapfloat(input_temp * VOLTAGE_COEFFICIENT * calibration_coefficient + voltage_offset, 0, input_range, 0, output_scale); // 5 / 1024.0 / (float)(R2 / (float)(R1 + R2))
  SendFloats(input_volt, output_scale);
}

void setup()
{
  Serial.begin(9600);

  // SaveArguments();
  LoadArguments();
  analogReference(DEFAULT);
  // SaveArguments();
  pinMode(CLK, OUTPUT);
  pinMode(STB, OUTPUT);
  pinMode(DIO, OUTPUT);
  pinMode(BTD, INPUT_PULLUP);
  digitalWrite(STB, HIGH);
  SendByte(0x00); // Clear display
  SendByte(0x00); // Clear display
  delay(2500);

  // while (1)
  // {
  //   uint8_t buttons = 0;
  //   SendByte(0x00);
  //   SendByte(0x00);
  //   buttons = buttons | ((!digitalRead(BTD)));
  //   Serial.println(buttons);
  // }
}
void loop()
{
  analogInput.update();
  filterInput.update();

  // Input reading and processing
  // Main Display
  if (mode == DISPLAY_MODE)
  {
    handleMainDisplay();
  }

  // Display the current mode and values
  if (mode == MENU_MODE)
  {
    handleMenuDisplay();
    if (millis() - button_time > 10000)
      mode = DISPLAY_MODE;
  }

  // Edit Mode Display
  if (mode == EDIT_MODE)
  {
    handleEditModeDisplay();
    if (millis() - button_time > 10000)
      mode = DISPLAY_MODE;
  }

  // Process Buttons
  uint8_t buttons = ReadButtons();
  Serial.println(buttons);
  // Serial.println(buttons);
  handleButtonPress(buttons);
}