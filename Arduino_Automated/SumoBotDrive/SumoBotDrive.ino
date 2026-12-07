// Test file for checking the different mechanics from the library

#include <Wire.h>
#include <Zumo32U4.h>

                        
Zumo32U4Motors motors;
Zumo32U4ButtonA buttonA;
Zumo32U4OLED display;
Zumo32U4LineSensors lineSensors;        //The one that looks down
Zumo32U4ProximitySensors proxSensors;   //The one that looks for enemy object

//Settings
const int DRIVE_SPEED = 150;
const int TURN_SPEED  = 150;
const int DRIVE_TIME  = 1500;
const int TURN_TIME   = 1850;

//Sensor test settings
const unsigned int BLACK_THRESHOLD = 850;  // line sensor: above this = black, below = white
const uint8_t OPPONENT_THRESHOLD   = 3;    // prox sensor: from this number = opponent seen

unsigned int lineValues[3]; 


void setup()
{
  lineSensors.initThreeSensors();
  proxSensors.initThreeSensors();

  display.setLayout21x8();   
  display.clear();
}

void loop()
{
  // Button A starts the driving test
  if (buttonA.getSingleDebouncedPress())
  {
    driveTest();
  }

  // Sensor test that reads the sensors and shows them on the screen
  lineSensors.read(lineValues);
  proxSensors.read();

  display.gotoXY(0, 0);
  display.print(F("Press A = drive test"));

  showLineSensor(2, 'L', lineValues[0]);
  showLineSensor(3, 'C', lineValues[1]);
  showLineSensor(4, 'R', lineValues[2]);

  showProxSensors();
}

void driveTest()
{
  display.clear();
  display.print(F("Driving"));
  delay(1000);


  //Driving Test first driving forward with the motors using the DRIVE_SPEED with both wheels.
  motors.setSpeeds(DRIVE_SPEED, DRIVE_SPEED);
  delay(DRIVE_TIME);

  motors.setSpeeds(TURN_SPEED, -TURN_SPEED);
  delay(TURN_TIME);

  // Stop
  motors.setSpeeds(0, 0);
  display.clear();
}

// Shows one line sensor on one row: its name, BLACK or WHITE, and the number (0-2000)
void showLineSensor(uint8_t row, char name, unsigned int value)
{
  display.gotoXY(0, row);
  display.print(name);
  display.print(F(": "));

  if (value > BLACK_THRESHOLD)
  {
    display.print(F("BLACK "));
  }
  else
  {
    display.print(F("WHITE "));
  }

  display.print(value);
  display.print(F("   "));   // spaces erase old digits when the number gets shorter
}

// Shows the proximity sensors (0 = nothing, 6 = very close) and where the opponent is
void showProxSensors()
{
  uint8_t left       = proxSensors.countsLeftWithLeftLeds();
  uint8_t frontLeft  = proxSensors.countsFrontWithLeftLeds();
  uint8_t frontRight = proxSensors.countsFrontWithRightLeds();
  uint8_t right      = proxSensors.countsRightWithRightLeds();

  // Every number is only one digit, so they always stay in the same place
  display.gotoXY(0, 5);
  display.print(F("Prox  L FL FR  R"));
  display.gotoXY(6, 6);
  display.print(left);
  display.print(F("  "));
  display.print(frontLeft);
  display.print(F("  "));
  display.print(frontRight);
  display.print(F("  "));
  display.print(right);

  display.gotoXY(0, 7);
  display.print(F("Opponent: "));
  if (frontLeft >= OPPONENT_THRESHOLD || frontRight >= OPPONENT_THRESHOLD)
  {
    display.print(F("FRONT"));
  }
  else if (left >= OPPONENT_THRESHOLD)
  {
    display.print(F("LEFT "));
  }
  else if (right >= OPPONENT_THRESHOLD)
  {
    display.print(F("RIGHT"));
  }
  else
  {
    display.print(F("none "));
  }
}
