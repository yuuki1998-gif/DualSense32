#include <ds_connect_rumble.h>

/* Up here rather than beside the tests that use it: the Arduino build writes
 * a declaration for every function near the top of the sketch, and those for
 * the fake link name types from this header. */
#ifdef ARDUINO
#include <DualSense32.h>
#endif

/*
 * ConnectRumble — checks the short buzz a pad gets when it connects.
 *
 * No controller needed. The first half drives the decision on its own and
 * runs anywhere, a PC included: it only says when to start and when to put
 * the sketch's rumble back. The second half runs DualSense32 itself over a
 * pretend link that records what would have gone on the wire, so it needs a
 * board, but still no pad.
 *
 * What it cannot tell you is whether the buzz is felt. That takes a pad in
 * a hand.
 *
 * The second half also checks what a sketch reads around a connection:
 * sticks centred and nothing pressed until the pad's first report, rather
 * than zeros (a stick read as fully over) or the last connection's values.
 */

static int passCount = 0, failCount = 0;

static void check(const char* name, bool ok) {
  if (ok) { passCount++; return; }
  failCount++;
  Serial.printf("  FAIL  %s\n", name);
}

static void checkInt(const char* name, long got, long want) {
  if (got == want) { passCount++; return; }
  failCount++;
  Serial.printf("  FAIL  %s: got %ld, want %ld\n", name, got, want);
}

#define NOTHING DS_CONNECT_RUMBLE_NOTHING
#define START   DS_CONNECT_RUMBLE_START
#define RESTORE DS_CONNECT_RUMBLE_RESTORE

/* ------------------------------------------------------------- the decision */

static void testOneConnection() {
  Serial.println("one connection");
  ds_connect_rumble_t cr;
  ds_connect_rumble_init(&cr, 0, 120, 150);

  checkInt("quiet while nothing is connected",
           ds_connect_rumble_step(&cr, false, 0), NOTHING);
  checkInt("connecting starts it", ds_connect_rumble_step(&cr, true, 10), START);
  checkInt("only on the edge", ds_connect_rumble_step(&cr, true, 20), NOTHING);

  /* Over Bluetooth the first report can be held until the pad names itself.
   * The length is counted from when it actually went out, or a slow pad
   * would get a shorter buzz, or none. */
  checkInt("time does not run before it goes out",
           ds_connect_rumble_step(&cr, true, 5000), NOTHING);
  check("busy while held", ds_connect_rumble_busy(&cr));

  ds_connect_rumble_sent(&cr, 5000);
  checkInt("still running one ms short",
           ds_connect_rumble_step(&cr, true, 5149), NOTHING);
  checkInt("then the sketch's rumble goes back",
           ds_connect_rumble_step(&cr, true, 5150), RESTORE);
  check("idle afterwards", !ds_connect_rumble_busy(&cr));
  checkInt("and stays quiet", ds_connect_rumble_step(&cr, true, 9000), NOTHING);
}

static void testEveryConnection() {
  Serial.println("every connection");
  ds_connect_rumble_t cr;
  ds_connect_rumble_init(&cr, 0, 120, 150);

  ds_connect_rumble_step(&cr, true, 0);
  ds_connect_rumble_sent(&cr, 0);
  ds_connect_rumble_step(&cr, true, 150);

  checkInt("dropping out after it ended is quiet",
           ds_connect_rumble_step(&cr, false, 1000), NOTHING);
  checkInt("coming back starts it again",
           ds_connect_rumble_step(&cr, true, 2000), START);
}

static void testAlreadyConnected() {
  Serial.println("already connected");
  ds_connect_rumble_t cr;
  ds_connect_rumble_init(&cr, 0, 120, 150);

  /* A pad on a cable can be up before the first update(). That is still a
   * connection the person holding it has not been told about. */
  checkInt("first look already connected starts it",
           ds_connect_rumble_step(&cr, true, 0), START);
}

static void testSketchTakesOver() {
  Serial.println("the sketch takes over");
  ds_connect_rumble_t cr;
  ds_connect_rumble_init(&cr, 0, 120, 150);

  ds_connect_rumble_step(&cr, true, 0);
  ds_connect_rumble_sent(&cr, 100);
  ds_connect_rumble_cancel(&cr);
  check("idle once the sketch has set its own", !ds_connect_rumble_busy(&cr));
  checkInt("its rumble is not put back over",
           ds_connect_rumble_step(&cr, true, 250), NOTHING);

  /* Cancelling with nothing running changes nothing. */
  ds_connect_rumble_cancel(&cr);
  checkInt("idle cancel is harmless", ds_connect_rumble_step(&cr, true, 300), NOTHING);
}

static void testDropsOut() {
  Serial.println("drops out part way");
  ds_connect_rumble_t cr;
  ds_connect_rumble_init(&cr, 0, 120, 150);

  /* Output is remembered state. Left as the buzz, it would go out with the
   * first report of the next connection and never stop. */
  ds_connect_rumble_step(&cr, true, 0);
  ds_connect_rumble_sent(&cr, 0);
  checkInt("losing the pad mid-buzz puts the rumble back",
           ds_connect_rumble_step(&cr, false, 50), RESTORE);
  checkInt("and the next connection buzzes again",
           ds_connect_rumble_step(&cr, true, 60), START);

  ds_connect_rumble_t held;
  ds_connect_rumble_init(&held, 0, 120, 150);
  ds_connect_rumble_step(&held, true, 0);
  checkInt("losing it before it went out puts it back too",
           ds_connect_rumble_step(&held, false, 10), RESTORE);
}

static void testOff() {
  Serial.println("turned off");
  ds_connect_rumble_t cr;

  ds_connect_rumble_init(&cr, 0, 120, 0);
  checkInt("zero length is off", ds_connect_rumble_step(&cr, true, 0), NOTHING);

  ds_connect_rumble_init(&cr, 0, 0, 150);
  checkInt("zero strength is off", ds_connect_rumble_step(&cr, true, 0), NOTHING);

  /* Turning it on mid-connection waits for the next one rather than
   * buzzing at some arbitrary moment. */
  ds_connect_rumble_set(&cr, 0, 120, 150);
  checkInt("turned on while connected waits",
           ds_connect_rumble_step(&cr, true, 10), NOTHING);
  ds_connect_rumble_step(&cr, false, 20);
  checkInt("the next connection has it",
           ds_connect_rumble_step(&cr, true, 30), START);
  checkInt("with the new strength", cr.right, 120);
}

static void testClock() {
  Serial.println("clock");
  ds_connect_rumble_t cr;
  ds_connect_rumble_init(&cr, 0, 120, 150);

  /* millis() wraps after 49 days. A robot left on that long is rare; a
   * buzz that then never ends is worse than rare. */
  ds_connect_rumble_step(&cr, true, 0xFFFFFF80u);
  ds_connect_rumble_sent(&cr, 0xFFFFFF80u);
  checkInt("across the wrap, still running",
           ds_connect_rumble_step(&cr, true, 0x00000015u), NOTHING);
  checkInt("across the wrap, ends on time",
           ds_connect_rumble_step(&cr, true, 0x00000016u), RESTORE);

  /* Only the first report that carries it starts the clock. */
  ds_connect_rumble_init(&cr, 0, 120, 150);
  ds_connect_rumble_step(&cr, false, 0);
  ds_connect_rumble_sent(&cr, 5);
  check("a report while idle starts nothing", !ds_connect_rumble_busy(&cr));
  ds_connect_rumble_step(&cr, true, 100);
  ds_connect_rumble_sent(&cr, 100);
  ds_connect_rumble_sent(&cr, 200);
  checkInt("later reports do not restart it",
           ds_connect_rumble_step(&cr, true, 250), RESTORE);
}

/* ------------------------------------------------- DualSense32 on a fake link */

#ifdef ARDUINO
/*
 * A link that connects when told to and keeps the last report it was given.
 * USB, because there the pad is named from the first frame and nothing is
 * held back, so what comes out is only what this test caused.
 */
static ds_transport_t fake;
static uint8_t lastReport[DS_OUT_MAX_SIZE];
static uint16_t lastLen;
static int sends;

static bool fakeBegin(ds_transport_t*, const uint8_t*) { return true; }

static bool fakeSend(ds_transport_t*, const uint8_t* report, uint16_t len) {
  memcpy(lastReport, report, len);
  lastLen = len;
  sends++;
  return true;
}

static void freshFake() {
  memset(&fake, 0, sizeof(fake));
  fake.link = DS_LINK_USB;
  fake.begin = fakeBegin;
  fake.send = fakeSend;
  lastLen = 0;
  sends = 0;
}

static void plugIn() {
  fake.device = DS_DEVICE_DUALSENSE;
  fake.device_named = true;
  fake.on_state(DS_CONNECTED, fake.user);
}

static void pullOut() { fake.on_state(DS_DISCONNECTED, fake.user); }

/* The last report, compared with one built from nothing but this rumble. */
static bool lastRumbleIs(uint8_t left, uint8_t right) {
  ds_output_t want;
  uint8_t buf[DS_OUT_MAX_SIZE];
  ds_output_init(&want);
  want.set_rumble = true;
  want.rumble_left = left;
  want.rumble_right = right;
  uint16_t n = ds_build_output_dev(&want, DS_LINK_USB, DS_DEVICE_DUALSENSE,
                                   buf, sizeof(buf));
  return n != 0 && n == lastLen && memcmp(buf, lastReport, n) == 0;
}

static void testClassBuzzes() {
  Serial.println("DualSense32: buzz and stop");
  freshFake();
  DualSense32 pad(&fake);
  pad.sendInterval(0);
  pad.begin();

  pad.update();
  checkInt("nothing goes out unplugged", sends, 0);

  plugIn();
  pad.update();
  checkInt("one report on connecting", sends, 1);
  check("carrying the default buzz",
        lastRumbleIs(DS_CONNECT_RUMBLE_LEFT, DS_CONNECT_RUMBLE_RIGHT));

  delay(DS_CONNECT_RUMBLE_MS + 20);
  pad.update();
  checkInt("one more to stop it", sends, 2);
  check("motors back to zero", lastRumbleIs(0, 0));

  pad.update();
  checkInt("then silence", sends, 2);
}

static void testClassSketchWins() {
  Serial.println("DualSense32: the sketch's rumble wins");
  freshFake();
  DualSense32 pad(&fake);
  pad.sendInterval(0);
  pad.begin();
  plugIn();
  pad.update();

  pad.rumble(200, 0);
  pad.update();
  check("the sketch's rumble goes out", lastRumbleIs(200, 0));

  int before = sends;
  delay(DS_CONNECT_RUMBLE_MS + 20);
  pad.update();
  checkInt("the library does not stop it", sends, before);
  check("still the sketch's", lastRumbleIs(200, 0));
}

static void testClassSameValueEveryFrame() {
  Serial.println("DualSense32: a sketch writing the same rumble every frame");
  freshFake();
  DualSense32 pad(&fake);
  pad.sendInterval(0);
  pad.begin();
  plugIn();

  /* The DualShock4 examples do pad.rumble(l2, r2) every loop. With the
   * triggers at rest that is 0, 0 -- what the buzz hands back anyway -- and
   * it must not cut the buzz off before the motors spin up. */
  pad.rumble(0, 0);
  pad.update();
  check("the buzz goes out", lastRumbleIs(DS_CONNECT_RUMBLE_LEFT,
                                          DS_CONNECT_RUMBLE_RIGHT));
  pad.rumble(0, 0);
  pad.update();
  check("repeating the resting value leaves it running",
        lastRumbleIs(DS_CONNECT_RUMBLE_LEFT, DS_CONNECT_RUMBLE_RIGHT));
  delay(DS_CONNECT_RUMBLE_MS + 20);
  pad.rumble(0, 0);
  pad.update();
  check("it still ends on time", lastRumbleIs(0, 0));

  /* A trigger pulled during the buzz is the sketch wanting something else. */
  pullOut();
  pad.update();
  plugIn();
  pad.update();
  pad.rumble(0, 90);
  pad.update();
  check("a different value takes over", lastRumbleIs(0, 90));
}

static void testClassPutsBack() {
  Serial.println("DualSense32: puts the sketch's rumble back");
  freshFake();
  DualSense32 pad(&fake);
  pad.sendInterval(0);
  pad.begin();

  /* Set before the pad was there: without the buzz, this is what the first
   * report would have carried, so it is what the buzz hands back. */
  pad.rumble(50, 60);
  plugIn();
  pad.update();
  check("the buzz first",
        lastRumbleIs(DS_CONNECT_RUMBLE_LEFT, DS_CONNECT_RUMBLE_RIGHT));
  delay(DS_CONNECT_RUMBLE_MS + 20);
  pad.update();
  check("then what the sketch had", lastRumbleIs(50, 60));

  /* Dropping out mid-buzz leaves the sketch's value, not the buzz, waiting
   * for the next connection. If the buzz were left behind, the next one
   * would keep it as "the sketch's" and hand it back for ever. */
  pad.rumble(0, 0);
  pad.update();
  pullOut();
  pad.update();
  plugIn();
  pad.update();
  check("a buzz on reconnecting",
        lastRumbleIs(DS_CONNECT_RUMBLE_LEFT, DS_CONNECT_RUMBLE_RIGHT));
  pullOut();
  pad.update();   /* gone mid-buzz */
  plugIn();
  pad.update();
  check("a fresh buzz on the next connection",
        lastRumbleIs(DS_CONNECT_RUMBLE_LEFT, DS_CONNECT_RUMBLE_RIGHT));
  delay(DS_CONNECT_RUMBLE_MS + 20);
  pad.update();
  check("ending at the sketch's zero", lastRumbleIs(0, 0));
}

/* A DualSense USB input report: these sticks, the hat at rest, cross as
 * given, everything else zero. */
static void feed(uint8_t lx, uint8_t ly, bool cross) {
  uint8_t r[DS5_IN_USB_SIZE];
  memset(r, 0, sizeof(r));
  r[0] = DS5_IN_USB;
  r[1] = lx;
  r[2] = ly;
  r[3] = 128;
  r[4] = 128;
  r[8] = 0x08 | (cross ? 0x20 : 0);
  fake.on_report(r, sizeof(r), fake.user);
}

static bool atRest(DualSense32& pad) {
  return pad.leftX() == 0 && pad.leftY() == 0 && pad.rightX() == 0 &&
         pad.rightY() == 0 && pad.l2() == 0 && pad.r2() == 0 &&
         !pad.down(DS_CROSS) && !pad.down(DS_UP);
}

static void testClassAtRestUntilFirstReport() {
  Serial.println("DualSense32: what is read before the pad's first report");
  freshFake();
  DualSense32 pad(&fake);
  pad.sendInterval(0);
  pad.begin();

  /* A robot reads the sticks as soon as connected() says yes. Zeros there
   * are a stick held fully over. */
  plugIn();
  pad.update();
  check("connected before any report", pad.connected());
  check("sticks centred, nothing pressed, before the first report",
        atRest(pad));

  feed(255, 0, true);
  pad.update();
  check("the first report shows through", pad.leftX() > 0 &&
                                          pad.leftY() < 0 &&
                                          pad.down(DS_CROSS));

  pullOut();
  pad.update();
  check("at rest while disconnected", atRest(pad));

  /* The last connection's stick must not come back with the next one. */
  plugIn();
  pad.update();
  check("at rest again on reconnecting, not the old values", atRest(pad));

  /* Nor a report that was still in flight when the link dropped. */
  pullOut();
  feed(0, 255, true);
  pad.update();
  plugIn();
  pad.update();
  check("a report from before the drop is not used", atRest(pad));

  feed(128, 0, false);
  pad.update();
  check("a fresh report after reconnecting is used",
        pad.leftX() == 0 && pad.leftY() < 0 && !pad.down(DS_CROSS));
}

static void testClassOff() {
  Serial.println("DualSense32: turned off");
  freshFake();
  DualSense32 pad(&fake);
  pad.sendInterval(0);
  pad.connectRumble(0, 0, 0);
  pad.begin();
  plugIn();
  pad.update();
  checkInt("nothing goes out when it is off", sends, 0);
}
#endif

/* ------------------------------------------------------------------- runner */

static void runAll() {
  passCount = failCount = 0;
  Serial.println();
  Serial.println("=== DualSense32 connect rumble self-test ===");
  testOneConnection();
  testEveryConnection();
  testAlreadyConnected();
  testSketchTakesOver();
  testDropsOut();
  testOff();
  testClock();
#ifdef ARDUINO
  testClassBuzzes();
  testClassSketchWins();
  testClassSameValueEveryFrame();
  testClassPutsBack();
  testClassOff();
  testClassAtRestUntilFirstReport();
#endif
  Serial.println();
  Serial.printf("%d passed, %d failed  ->  %s\n", passCount, failCount,
                failCount == 0 ? "PASS" : "*** FAILURES");
}

void setup() {
  Serial.begin(115200);
  delay(400);
  runAll();
}

void loop() {
  delay(4000);
  runAll();
}
