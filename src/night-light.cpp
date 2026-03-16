// Include Particle Device OS APIs
#include "Particle.h"

// Keep cloud disconnected by default to save battery.
SYSTEM_MODE(SEMI_AUTOMATIC);

// Run the application and system concurrently in separate threads
// SYSTEM_THREAD(ENABLED);

// Show system, cloud connectivity, and application logs over USB
// View logs with CLI using 'particle serial monitor --follow'
SerialLogHandler logHandler(LOG_LEVEL_INFO);

namespace
{

  constexpr pin_t LED_PIN = D7;
  constexpr pin_t PHOTO_PIN = A2;

  // Argon analogRead is 12-bit by default (0-4095).
  constexpr int DARK_ENTER_THRESHOLD = 500;
  constexpr int DARK_EXIT_THRESHOLD = 700;

  // Sleep profile tuned for max battery usage.
  constexpr std::chrono::milliseconds BRIGHT_SLEEP_MS(600000); // 10 minutes
  constexpr std::chrono::milliseconds DARK_SLEEP_MS(8000);

  constexpr bool ENABLE_TUNING_FEATURES = false;
  constexpr unsigned long CLOUD_STATUS_INTERVAL_MS = 10000;

  bool isDark = false;
  bool ledIsOn = false;
  int lastLightValue = 0;
  unsigned long lastCloudStatusMs = 0;
  bool cloudStatusStreamEnabled = false;

  String buildStatusPayload()
  {
    return String::format(
        "led=%s,dark=%s,light=%d",
        ledIsOn ? "on" : "off",
        isDark ? "yes" : "no",
        lastLightValue);
  }

  void printStatusToSerial(const char *prefix)
  {
    if (!Serial.isConnected())
    {
      return;
    }

    Serial.printlnf("[%s] %s", prefix, buildStatusPayload().c_str());
  }

  void setCloudStatusStreaming(bool enabled)
  {
    cloudStatusStreamEnabled = enabled;
    if (cloudStatusStreamEnabled)
    {
      if (!Particle.connected())
      {
        Particle.connect();
      }
      lastCloudStatusMs = 0;
    }
    else if (Particle.connected())
    {
      Particle.disconnect();
    }
  }

  int cloudStatusControl(String command)
  {
    command.trim();
    command.toLowerCase();

    if (command == "on" || command == "start")
    {
      setCloudStatusStreaming(true);
      return 1;
    }

    if (command == "off" || command == "stop")
    {
      setCloudStatusStreaming(false);
      return 1;
    }

    if (command == "now")
    {
      if (!Particle.connected())
      {
        Particle.connect();
        waitFor(Particle.connected, 15000);
      }
      if (Particle.connected())
      {
        Particle.publish("night_light_status", buildStatusPayload(), PRIVATE);
        return 1;
      }
      return -1;
    }

    return 0;
  }

  void handleSerialCommands()
  {
    if (!Serial.isConnected() || !Serial.available())
    {
      return;
    }

    String command = Serial.readStringUntil('\n');
    command.trim();
    command.toLowerCase();

    if (command == "status")
    {
      printStatusToSerial("status");
      return;
    }

    if (command == "cloud on")
    {
      setCloudStatusStreaming(true);
      Serial.println("Cloud status stream enabled.");
      return;
    }

    if (command == "cloud off")
    {
      setCloudStatusStreaming(false);
      Serial.println("Cloud status stream disabled.");
      return;
    }

    if (command == "help")
    {
      Serial.println("Commands: status | cloud on | cloud off | help");
      return;
    }

    Serial.println("Unknown command. Type 'help'.");
  }

  void publishStatusIfDue(unsigned long nowMs)
  {
    if (!cloudStatusStreamEnabled)
    {
      return;
    }

    if (!Particle.connected())
    {
      Particle.connect();
      return;
    }

    if (lastCloudStatusMs == 0 || nowMs - lastCloudStatusMs >= CLOUD_STATUS_INTERVAL_MS)
    {
      Particle.publish("night_light_status", buildStatusPayload(), PRIVATE);
      lastCloudStatusMs = nowMs;
    }
  }

  void printStatusEveryLoop()
  {
    printStatusToSerial("loop");
    Log.info("loop %s", buildStatusPayload().c_str());
  }

  int readLightLevel()
  {
    return analogRead(PHOTO_PIN);
  }

  void updateDarkState(int lightValue)
  {
    if (!isDark && lightValue <= DARK_ENTER_THRESHOLD)
    {
      isDark = true;
    }
    else if (isDark && lightValue >= DARK_EXIT_THRESHOLD)
    {
      isDark = false;
    }
    else
    {
      // Avoid getting stuck in the hysteresis band after startup.
      const int midpoint = (DARK_ENTER_THRESHOLD + DARK_EXIT_THRESHOLD) / 2;
      if (!isDark && lightValue <= midpoint)
      {
        isDark = true;
      }
      else if (isDark && lightValue >= midpoint)
      {
        isDark = false;
      }
    }
  }

  std::chrono::milliseconds runOneWakeCycle()
  {
    const int lightValue = readLightLevel();
    lastLightValue = lightValue;
    updateDarkState(lightValue);

    if (!isDark)
    {
      digitalWrite(LED_PIN, LOW);
      ledIsOn = false;
      Log.info("light=%d state=bright led=off", lightValue);
      return BRIGHT_SLEEP_MS;
    }

    digitalWrite(LED_PIN, HIGH);
    ledIsOn = true;
    Log.info("light=%d state=dark led=on", lightValue);
    return DARK_SLEEP_MS;
  }

  void sleepFor(std::chrono::milliseconds duration)
  {
    SystemSleepConfiguration sleepConfig;
    sleepConfig.mode(SystemSleepMode::ULTRA_LOW_POWER).duration(duration);
    System.sleep(sleepConfig);
  }

} // namespace

// setup() runs once, when the device is first turned on
void setup()
{
  if (ENABLE_TUNING_FEATURES)
  {
    Serial.begin(115200);
  }

  pinMode(LED_PIN, OUTPUT);
  pinMode(PHOTO_PIN, INPUT);

  // Initialize state from the first sensor sample so LED behavior is correct immediately at boot.
  const int initialLight = readLightLevel();
  lastLightValue = initialLight;
  isDark = initialLight <= DARK_ENTER_THRESHOLD;
  ledIsOn = isDark;
  digitalWrite(LED_PIN, ledIsOn ? HIGH : LOW);

  if (ENABLE_TUNING_FEATURES)
  {
    Particle.function("statusCtrl", cloudStatusControl);
    printStatusToSerial("boot");
  }
}

// loop() runs over and over again, as quickly as it can execute.
void loop()
{
  if (ENABLE_TUNING_FEATURES)
  {
    handleSerialCommands();
  }

  const std::chrono::milliseconds sleepDuration = runOneWakeCycle();
  if (ENABLE_TUNING_FEATURES)
  {
    const unsigned long nowMs = millis();
    printStatusEveryLoop();
    publishStatusIfDue(nowMs);
  }

  // While debugging cloud status, stay awake so updates can be sent every 10 seconds.
  if (ENABLE_TUNING_FEATURES || cloudStatusStreamEnabled)
  {
    delay(500);
    return;
  }

  sleepFor(sleepDuration);
}