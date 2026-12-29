# Arduino Flappy Bird

Flappy Bird on an 8x8 LED matrix, driven directly by an Arduino Uno and controlled with a joystick. Play alone, or wire two boards together and race a friend through the same pipes.

```
. . . . . # . .
. . . . . # . .        #  pipe    (green)
. . . . . . . .        O  bird    (red)
. O . . . . . .        =  ground  (blue)
. . . . . . . .
. . . . . # . .
. . . . . # . .
= = = = = = = =
```

## How to play

1. Power on the board **without touching the joystick**. It measures the stick's center position at startup.
2. The bird hovers on the start screen. Flick the joystick to start.
3. Each flick is one flap. Either direction along the connected axis works, but the stick must return to center before it can flap again, so holding it does nothing.
4. Fly through the 3-LED gaps. Hitting a pipe or the ground ends the game. The top of the screen is safe.
5. After a solo crash, the screen blinks to show where you hit. Wait 1.5 seconds, then flick to return to the start screen, and flick again to play.

You score one point per pipe. Scores are not shown on the matrix; to see them, open the Serial Monitor at **115200 baud**.

## Multiplayer

Two players each use their own board, matrix and joystick. Both get identical pipes, and **the last bird flying wins**.

### Connecting the boards

Load the same sketch on both boards, then connect:

| Board A | Board B |
| --- | --- |
| TX (pin 1) | RX (pin 0) |
| RX (pin 0) | TX (pin 1) |
| GND | GND |

> **Unplug the TX/RX wires before uploading.** Those pins are shared with USB, so leaving them connected can make uploads fail.

### Playing a match

1. When the boards detect each other, the **top-right LED** lights up on both start screens.
2. Each player flicks their joystick to ready up. Your bird blinks while you wait for the other player.
3. Once both are ready, the game starts on both boards.
4. When someone crashes, the winner sees a **check mark** and the loser sees an **X**.
5. After 1.5 seconds, each player flicks to return to the start screen for a rematch.

If no partner is detected, flicking starts a solo game.

### How the link works

The boards exchange single-byte messages over serial:

| Byte | Meaning |
| --- | --- |
| `0xF0` | Hello, sent about every 250 ms. A partner counts as disconnected after 1 second of silence. |
| `0xF1` | Ready. The next byte is that player's random seed. |
| `0xF2` | I crashed, so you win. |

Each board XORs the two seeds to get the same random seed, so both generate the same pipes without sending any pipe positions. Score text shares the serial line, but it is plain ASCII and never matches a message byte, so the other board ignores it.

## Hardware

For each player:

- Arduino Uno
- 8x8 LED matrix: red LEDs in column 1 (the bird), blue in row 7 (the ground), green everywhere else
- Analog joystick (one axis is used)
- Drive circuitry and current-limiting resistors suited to your LEDs

Rows and columns are numbered from 0, starting at the top left.

| Matrix line | 0 | 1 | 2 | 3 | 4 | 5 | 6 | 7 |
| --- | --- | --- | --- | --- | --- | --- | --- | --- |
| **Row pin** (top to bottom) | 13 | 12 | 11 | 10 | 9 | 8 | 7 | 6 |
| **Column pin** (left to right) | A3 | A2 | A1 | A0 | 5 | 4 | 3 | 2 |

The joystick output goes to **A4**, with its power and ground to 5V and GND.

An LED lights when both its row pin and column pin are `LOW`, so the row side needs drivers that switch on with a `LOW` signal. If your circuit works differently, change `ROW_ON`, `ROW_OFF`, `COL_ON` and `COL_OFF` at the top of the sketch.

## Install

1. Open [`flappy_bird_gravity/flappy_bird_gravity.ino`](flappy_bird_gravity/flappy_bird_gravity.ino) in the Arduino IDE.
2. Select **Arduino Uno** and your port.
3. Click **Upload**. No extra libraries are needed.

## How it works

**Display.** 16 pins control 64 LEDs through multiplexing. The Arduino lights one row at a time for 1 ms each, and the full matrix refreshes about 125 times per second, fast enough to look steady.

**Physics.** The bird has a decimal position and velocity. Gravity pulls it down, a flap sets its velocity upward, and its position is rounded to the nearest LED for drawing and collisions.

**Pipes.** Every 400 ms the pipes move one column left. A new pipe with a random gap appears every 4 columns.

**The bird's column.** Column 1 has only red LEDs, so a pipe there would look like part of the bird. During play, a pipe reaching that column is drawn in column 0 instead. After a solo crash, it is drawn in its true position.

**Game states.** The main loop reads the joystick and serial link, updates the current state (`READY`, `PLAYING` or `GAME_OVER`), then draws a frame.

## Tuning

Change these constants at the top of the sketch. For multiplayer, use the same values on both boards.

| Constant | Default | Effect |
| --- | --- | --- |
| `SCROLL_MS` | 400 | Time between pipe steps; lower is faster |
| `PIPE_SPACING` | 4 | Columns between pipes |
| `GAP_SIZE` | 3 | Gap height in LEDs |
| `GRAVITY` | 10.0 | Downward acceleration (rows/s²) |
| `FLAP_VELOCITY` | 6.5 | Upward speed after a flap (rows/s) |
| `MAX_FALL` | 7.0 | Maximum falling speed (rows/s) |
| `JOY_DEADZONE` | 200 | How far the stick must move to count as a flap |
