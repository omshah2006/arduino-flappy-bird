/*
Multiplayer Flappy Bird on an 8x8 LED matrix

Indexing Strategy:
Origin is top left LED
- columns are in increasing order from left to right
- rows are in increasing order from top to bottom
*/ 


// Pin Settings
const int columnPins[8] = {A3, A2, A1, A0, 5, 4, 3, 2};   // was horizontalPins
const int rowPins[8]    = {13, 12, 11, 10, 9, 8, 7, 6};   // was verticalPins

// ON and OFF settings (HIGH = Off, LOW = On)
const int ROW_ON  = LOW;
const int ROW_OFF = HIGH;
const int COL_ON  = LOW;
const int COL_OFF = HIGH;

// Horizontl Axist (pin A4 used for controlling flaps)
// A push in either direction counts as a flap.
const int JOY_PIN      = A4;
const int JOY_DEADZONE = 200;       // how far from center counts as a push

// Game Settings
const unsigned long ROW_ON_US    = 1000;  // time each row is lit (~125 Hz refresh)
const unsigned long SCROLL_MS    = 400;   // pipes move one column every 400 ms
const unsigned long RESTART_LOCK = 1500;  // ignore joystick briefly after a crash
const int PIPE_SPACING = 4;               // a new pipe every 4 columns
const int GAP_SIZE     = 3;               // opening is 3 LEDs tall

// Gravity Settings
const float GRAVITY       = 10.0;  // downward acceleration (rows / s^2)
const float FLAP_VELOCITY = 6.5;   // upward speed right after a flap (rows / s)
const float MAX_FALL      = 7.0;   // terminal velocity (rows / s)

// Terrain
const int BIRD_COL   = 1;
const int GROUND_ROW = 7;
const int PLAY_ROWS  = 7;                 

// Multiplayer setttings
const byte MSG_HELLO = 0xF0;   // connected
const byte MSG_READY = 0xF1;   // start
const byte MSG_LOSE  = 0xF2;   // someone lost
const unsigned long HELLO_MS     = 250;
const unsigned long LINK_TIMEOUT = 1000;  // partner counts as gone after this

// Result symbols, drawn on the green LEDs (columns 2-7, rows 0-5).
const int SYMBOL_LEFT = 2;
const char* const CHECK_MARK[6] = {
  "......",
  ".....#",
  "....#.",
  "...#..",
  "#.#...",
  ".#....",
};
const char* const CROSS_MARK[6] = {
  "#....#",
  ".#..#.",
  "..##..",
  "..##..",
  ".#..#.",
  "#....#",
};

// game state variables
byte pattern[8][8];       // 1 = LED on, 0 = LED off
int  pipeGapTop[8];       // per column: -1 = no pipe, else top row of the opening
float birdY;              // exact vertical position (0.0 = top row)
float birdVelocity;       // rows per second, positive = down
int  birdRow;             // birdY rounded to the nearest LED
int  score;
int  columnsSinceLastPipe;
int  joyCenter;
bool joyWasPushed = false;

enum GameState { READY, PLAYING, GAME_OVER };
GameState state = READY;

unsigned long lastScroll   = 0;
unsigned long lastPhysics  = 0;
unsigned long gameOverTime = 0;

// Multiplayer state
bool multiplayerGame = false;   // locked in when a game starts
bool iAmReady        = false;   // I flapped on the start screen
bool opponentReady   = false;   // the other player flapped on their start screen
bool wonGame         = false;
bool expectingSeed   = false;   // next byte received is the opponent's seed
bool heardOpponent   = false;
byte mySeed          = 0;
byte theirSeed       = 0;
unsigned long lastHeard = 0;
unsigned long lastHello = 0;

// input

// Returns true only on the moment the stick leaves center (one flap per flick).
bool flapPressed() {
  bool pushed = abs(analogRead(JOY_PIN) - joyCenter) > JOY_DEADZONE;
  bool justPushed = pushed && !joyWasPushed;
  joyWasPushed = pushed;
  return justPushed;
}

// game logic

void resetGame() {
  for (int c = 0; c < 8; c++) {
    pipeGapTop[c] = -1;
  }
  birdY = 3.0;
  birdVelocity = 0.0;
  birdRow = 3;
  score = 0;
  columnsSinceLastPipe = PIPE_SPACING;   // so a pipe spawns on the first scroll
  iAmReady = false;
  lastScroll = millis();
  lastPhysics = millis();
}

void flap() {
  birdVelocity = -FLAP_VELOCITY;
}

void startGame(unsigned long seed, bool multiplayer) {
  randomSeed(seed);
  resetGame();
  multiplayerGame = multiplayer;
  flap();
  state = PLAYING;
}

// Both players are ready. Mixing both seeds gives each board the same value,
// so both get the same pipes. (+1 because randomSeed ignores 0.)
void startMultiplayer() {
  opponentReady = false;
  startGame((mySeed ^ theirSeed) + 1, true);
  Serial.println("Multiplayer game started");
}

// Apply gravity and move the bird. Returns true if the bird hit the ground.
bool updateBird(unsigned long now) {
  float dt = (now - lastPhysics) / 1000.0;
  lastPhysics = now;

  birdVelocity += GRAVITY * dt;
  if (birdVelocity > MAX_FALL) {
    birdVelocity = MAX_FALL;
  }
  birdY += birdVelocity * dt;

  // Ceiling: stop at the top row instead of leaving the screen.
  if (birdY < 0.0) {
    birdY = 0.0;
    birdVelocity = 0.0;
  }

  // Ground: the bird would be drawn in row 7, so it crashed.
  bool hitGround = birdY > PLAY_ROWS - 0.5;
  if (hitGround) {
    birdY = PLAY_ROWS - 1;
  }

  birdRow = (int)(birdY + 0.5);
  return hitGround;
}

void scrollPipes() {
  // A pipe leaving the bird's column without a crash counts as passed.
  if (pipeGapTop[BIRD_COL] >= 0) {
    score++;
    Serial.print("Score: ");
    Serial.println(score);
  }

  // Shift pipes left. Each pipe lives in exactly one column, and it's
  // gone once it leaves the bird's column (column 0 is only for drawing).
  for (int c = BIRD_COL; c < 7; c++) {
    pipeGapTop[c] = pipeGapTop[c + 1];
  }
  pipeGapTop[0] = -1;

  // Spawn a new pipe at the right edge every PIPE_SPACING columns.
  columnsSinceLastPipe++;
  if (columnsSinceLastPipe >= PIPE_SPACING) {
    pipeGapTop[7] = random(0, PLAY_ROWS - GAP_SIZE + 1);   // 0..4
    columnsSinceLastPipe = 0;
  } else {
    pipeGapTop[7] = -1;
  }
}

bool birdHitPipe() {
  int gap = pipeGapTop[BIRD_COL];
  if (gap < 0) {
    return false;                         // no pipe in the bird's column
  }
  return birdRow < gap || birdRow >= gap + GAP_SIZE;
}

void enterGameOver(unsigned long now) {
  state = GAME_OVER;
  gameOverTime = now;
  if (!multiplayerGame) {
    Serial.print("Game over! Final score: ");
    Serial.println(score);
  } else if (wonGame) {
    Serial.println("You win!");
  } else {
    Serial.println("You lose!");
  }
}

// This player crashed.
void crash(unsigned long now) {
  if (multiplayerGame) {
    Serial.write(MSG_LOSE);               // tell the other board it won
  }
  wonGame = false;
  enterGameOver(now);
}

// Multiplayer link

bool isLinked(unsigned long now) {
  return heardOpponent && now - lastHeard < LINK_TIMEOUT;
}

void sendHello(unsigned long now) {
  if (now - lastHello >= HELLO_MS) {
    Serial.write(MSG_HELLO);
    lastHello = now;
  }
}

// Handle every byte the other board has sent since the last loop.
void readLink(unsigned long now) {
  while (Serial.available() > 0) {
    byte b = Serial.read();

    // The byte right after MSG_READY is the opponent's seed.
    if (expectingSeed) {
      expectingSeed = false;
      theirSeed = b;
      opponentReady = true;
      if (state == READY && iAmReady) {
        startMultiplayer();
      }
      continue;
    }

    if (b == MSG_HELLO || b == MSG_READY || b == MSG_LOSE) {
      heardOpponent = true;
      lastHeard = now;
    }

    if (b == MSG_READY) {
      expectingSeed = true;
    } else if (b == MSG_LOSE && state == PLAYING && multiplayerGame) {
      wonGame = true;                     // the other player crashed first
      enterGameOver(now);
    }
  }
}

// symbol to pattern

void drawSymbol(const char* const symbol[6]) {
  for (int r = 0; r < 6; r++) {
    for (int c = 0; c < 6; c++) {
      if (symbol[r][c] == '#') {
        pattern[r][SYMBOL_LEFT + c] = 1;
      }
    }
  }
}

// Build the pattern from the current game state.
void render() {
  unsigned long now = millis();

  for (int r = 0; r < 8; r++) {
    for (int c = 0; c < 8; c++) {
      pattern[r][c] = 0;
    }
  }

  // Multiplayer result screen: just the check or the cross.
  if (state == GAME_OVER && multiplayerGame) {
    drawSymbol(wonGame ? CHECK_MARK : CROSS_MARK);
    return;
  }

  // Ground
  for (int c = 0; c < 8; c++) {
    pattern[GROUND_ROW][c] = 1;
  }

  // Pipes: light every sky LED in the column except the opening.
  for (int c = 0; c < 8; c++) {
    int gap = pipeGapTop[c];
    if (gap < 0) continue;

    // A pipe in the bird's column is drawn one column to the left during
    // play (so it skips the red LEDs), and in the red column after a crash.
    int drawCol = c;
    if (c == BIRD_COL && state != GAME_OVER) {
      drawCol = 0;
    }

    for (int r = 0; r < PLAY_ROWS; r++) {
      if (r < gap || r >= gap + GAP_SIZE) {
        pattern[r][drawCol] = 1;
      }
    }
  }

  // Bird (blinks while waiting for the other player to flap).
  bool waiting = state == READY && iAmReady;
  if (!waiting || (now / 250) % 2 == 0) {
    pattern[birdRow][BIRD_COL] = 1;
  }

  // Link light: top-right LED on the start screen means a partner is connected.
  if (state == READY && isLinked(now)) {
    pattern[0][7] = 1;
  }

  // Singleplayer game over: blink the frozen scene.
  if (state == GAME_OVER && ((now - gameOverTime) / 250) % 2 == 1) {
    for (int r = 0; r < 8; r++) {
      for (int c = 0; c < 8; c++) {
        pattern[r][c] = 0;
      }
    }
  }
}

// Draw one full frame (all 8 rows). Call this every pass through loop().
void display() {
  for (int r = 0; r < 8; r++) {
    for (int c = 0; c < 8; c++) {
      digitalWrite(columnPins[c], pattern[r][c] ? COL_ON : COL_OFF);
    }
    digitalWrite(rowPins[r], ROW_ON);
    delayMicroseconds(ROW_ON_US);
    digitalWrite(rowPins[r], ROW_OFF);
  }
}

//  Arduino entry points 

void setup() {
  for (int i = 0; i < 8; i++) {
    pinMode(rowPins[i], OUTPUT);
    pinMode(columnPins[i], OUTPUT);
    digitalWrite(rowPins[i], ROW_OFF);      // start with every row disabled
    digitalWrite(columnPins[i], COL_OFF);
  }

  joyCenter = analogRead(JOY_PIN);          // don't touch the joystick at power-up

  Serial.begin(115200);                     // also the link to the other board
  resetGame();
  state = READY;
  Serial.println("Flap to start");
}

void loop() {
  unsigned long now = millis();
  bool flapNow = flapPressed();

  readLink(now);
  sendHello(now);

  switch (state) {
    case READY:
      // Bird hovers in place until a flap, like the real game.
      if (flapNow) {
        if (!isLinked(now)) {
          startGame(micros(), false);       // no partner: singleplayer
        } else if (!iAmReady) {
          iAmReady = true;
          mySeed = (micros() >> 2) & 0xFF;
          Serial.write(MSG_READY);
          Serial.write(mySeed);
          if (opponentReady) {
            startMultiplayer();             // they were already waiting
          }
        }
      }
      break;

    case PLAYING:
      if (flapNow) {
        flap();
      }

      if (updateBird(now)) {
        crash(now);
        break;
      }

      if (now - lastScroll >= SCROLL_MS) {
        scrollPipes();
        lastScroll += SCROLL_MS;
      }

      if (birdHitPipe()) {
        crash(now);
      }
      break;

    case GAME_OVER:
      // After a short pause, a flap returns to the start screen.
      if (now - gameOverTime >= RESTART_LOCK && flapNow) {
        resetGame();
        state = READY;
        Serial.println("Flap to start");
      }
      break;
  }

  render();
  display();
}