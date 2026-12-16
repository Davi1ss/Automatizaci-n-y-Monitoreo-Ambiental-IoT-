#include <WiFi.h>
#include <ThingSpeak.h>
#include <ESP32Servo.h>
#include <Wire.h>
#include <LiquidCrystal_I2C.h>

// ---------------- CREDENCIALES WIFI Y THINGSPEAK ----------------
const char* ssid = "Wokwi-GUEST";
const char* password = "";

unsigned long myChannelNumber = 3621460; // Reemplaza con tu Channel ID
const char* myWriteAPIKey = "E8NP1715YEMHMAHF"; // Reemplaza con tu Write API Key

WiFiClient client;

// Temporizador no bloqueante para ThingSpeak (mínimo 15000 ms en cuenta gratuita)
unsigned long ultimoEnvioTS = 0;
const unsigned long INTERVALO_TS = 20000; // Envía datos cada 20 segundos

// ---------------- PINES ----------------

// Pantalla LCD I2C (SDA en 22, SCL en 21)
const int pinSDA = 22;
const int pinSCL = 21;
LiquidCrystal_I2C lcd(0x27, 16, 2);

// Entrada
const int trigEntrada = 33;
const int echoEntrada = 25;

// Salida
const int trigSalida = 26;
const int echoSalida = 27;

// Estacionamientos
const int trigEspacios[] = {12, 4, 5};
const int echoEspacios[] = {14, 16, 18};

// LEDs
const int ledVerde = 19;
const int ledAmarillo = 17;
const int ledRojo = 0;

// Servo
const int pinServo = 2;
Servo barrera;

// ----------- VARIABLES -----------

const int DISTANCIA_CARRO = 4;
const int DISTANCIA_OCUPADO = 3;

bool espacios[3] = {false, false, false};
bool candidato[3] = {false, false, false};

int estabilidad[3] = {0, 0, 0};
int disponibles = 3;

enum Estado {
  LIBRE,
  ENTRANDO,
  SALIENDO,
  ESPERANDO
};

Estado estado = LIBRE;

int ultimoDisponibles = -1;
String ultimoMensaje = "";

// ----------- CONEXION WIFI -----------

void conectarWiFi() {
  if (WiFi.status() == WL_CONNECTED) return;

  lcd.clear();
  lcd.setCursor(0, 0);
  lcd.print("Conectando WiFi");
  Serial.print("Conectando a WiFi");

  WiFi.mode(WIFI_STA);
  WiFi.begin(ssid, password);

  int intentos = 0;
  while (WiFi.status() != WL_CONNECTED && intentos < 20) {
    delay(500);
    Serial.print(".");
    lcd.setCursor(intentos % 16, 1);
    lcd.print(".");
    intentos++;
  }

  lcd.clear();
  if (WiFi.status() == WL_CONNECTED) {
    Serial.println("\nWiFi conectado!");
    Serial.print("IP: ");
    Serial.println(WiFi.localIP());
    lcd.setCursor(0, 0);
    lcd.print("WiFi Conectado!");
  } else {
    Serial.println("\nNo se pudo conectar (modo local)");
    lcd.setCursor(0, 0);
    lcd.print("Sin WiFi (Local)");
  }
  delay(1500);
  lcd.clear();
}

// ----------- ENVIAR A THINGSPEAK -----------

void enviarDatosThingSpeak() {
  // Reconectar si se cayó el WiFi sin detener el estacionamiento
  if (WiFi.status() != WL_CONNECTED) {
    WiFi.begin(ssid, password);
    return;
  }

  // Asignar los 5 campos configurados en el canal
  ThingSpeak.setField(1, disponibles);
  ThingSpeak.setField(2, 3 - disponibles);
  ThingSpeak.setField(3, espacios[0] ? 1 : 0); // Cajón 1
  ThingSpeak.setField(4, espacios[1] ? 1 : 0); // Cajón 2
  ThingSpeak.setField(5, espacios[2] ? 1 : 0); // Cajón 3

  int codigoRespuesta = ThingSpeak.writeFields(myChannelNumber, myWriteAPIKey);

  if (codigoRespuesta == 200) {
    Serial.println(">> ThingSpeak: Datos actualizados correctamente.");
  } else {
    Serial.print(">> ThingSpeak Error HTTP: ");
    Serial.println(codigoRespuesta);
  }
}

// ----------- MEDIR DISTANCIA -----------

float medirDistancia(int trig, int echo) {
  digitalWrite(trig, LOW);
  delayMicroseconds(2);
  digitalWrite(trig, HIGH);
  delayMicroseconds(10);
  digitalWrite(trig, LOW);

  long duracion = pulseIn(echo, HIGH, 25000);
  if (duracion == 0) {
    return 999;
  }
  return duracion * 0.0343 / 2;
}

// ----------- ACTUALIZAR ESPACIOS -----------

void actualizarEspacios() {
  disponibles = 0;

  for (int i = 0; i < 3; i++) {
    float distancia = medirDistancia(trigEspacios[i], echoEspacios[i]);
    bool detectado = distancia > 0 && distancia < DISTANCIA_OCUPADO;

    if (detectado == candidato[i]) {
      estabilidad[i]++;
    } else {
      candidato[i] = detectado;
      estabilidad[i] = 1;
    }

    if (estabilidad[i] >= 3) {
      espacios[i] = candidato[i];
    }

    if (!espacios[i]) {
      disponibles++;
    }
  }
}

// ----------- ACTUALIZAR LEDS -----------

void actualizarLEDs() {
  digitalWrite(ledVerde, LOW);
  digitalWrite(ledAmarillo, LOW);
  digitalWrite(ledRojo, LOW);

  if (disponibles >= 2) {
    digitalWrite(ledVerde, HIGH);
  }
  else if (disponibles == 1) {
    digitalWrite(ledAmarillo, HIGH);
  }
  else {
    digitalWrite(ledRojo, HIGH);
  }
}

// ----------- ACTUALIZAR LCD -----------

void actualizarLCD(String mensajeEstado) {
  if (disponibles != ultimoDisponibles || mensajeEstado != ultimoMensaje) {
    lcd.setCursor(0, 0);
    lcd.print("Libres:");
    lcd.print(disponibles);
    lcd.print(" Ocup:");
    lcd.print(3 - disponibles);
    lcd.print("  ");

    lcd.setCursor(0, 1);
    lcd.print(mensajeEstado);
    for (int i = mensajeEstado.length(); i < 16; i++) {
      lcd.print(" ");
    }

    ultimoDisponibles = disponibles;
    ultimoMensaje = mensajeEstado;
  }
}

// ----------- BARRERA -----------

void abrirBarrera() {
  barrera.write(90);
}

void cerrarBarrera() {
  barrera.write(0);
}

// ----------- CONFIGURACION -----------

void setup() {
  Serial.begin(9600);

  Wire.begin(pinSDA, pinSCL);
  lcd.init();
  lcd.backlight();

  pinMode(trigEntrada, OUTPUT);
  pinMode(echoEntrada, INPUT);

  pinMode(trigSalida, OUTPUT);
  pinMode(echoSalida, INPUT);

  for (int i = 0; i < 3; i++) {
    pinMode(trigEspacios[i], OUTPUT);
    pinMode(echoEspacios[i], INPUT);
  }

  pinMode(ledVerde, OUTPUT);
  pinMode(ledAmarillo, OUTPUT);
  pinMode(ledRojo, OUTPUT);

  barrera.attach(pinServo);
  cerrarBarrera();

  // Conectar WiFi e inicializar ThingSpeak
  conectarWiFi();
  ThingSpeak.begin(client);

  Serial.println("ESTACIONAMIENTO INTELIGENTE INICIADO");
}

// ----------- LOOP PRINCIPAL -----------

void loop() {
  actualizarEspacios();
  actualizarLEDs();

  float entrada = medirDistancia(trigEntrada, echoEntrada);
  float salida = medirDistancia(trigSalida, echoSalida);

  bool carroEntrada = entrada < DISTANCIA_CARRO;
  bool carroSalida = salida < DISTANCIA_CARRO;

  String mensajeLCD = "";

  switch (estado) {

    case LIBRE:
      if (carroEntrada && disponibles > 0) {
        Serial.println("Vehiculo entrando");
        abrirBarrera();
        estado = ENTRANDO;
        mensajeLCD = "Bienvenido!";
      }
      else if (carroSalida) {
        Serial.println("Vehiculo saliendo");
        abrirBarrera();
        estado = SALIENDO;
        mensajeLCD = "Buen viaje!";
      }
      else if (carroEntrada && disponibles == 0) {
        Serial.println("ESTACIONAMIENTO LLENO");
        mensajeLCD = "LLENO - Sin cupo";
      }
      else {
        mensajeLCD = (disponibles > 0) ? "Pase adelante" : "Sin lugares";
      }
      break;

    case ENTRANDO:
      mensajeLCD = "Entrando...";
      if (carroSalida) {
        cerrarBarrera();
        Serial.println("Entrada completada");
        estado = ESPERANDO;
      }
      break;

    case SALIENDO:
      mensajeLCD = "Saliendo...";
      if (carroEntrada) {
        cerrarBarrera();
        Serial.println("Salida completada");
        estado = ESPERANDO;
      }
      break;

    case ESPERANDO:
      mensajeLCD = "Espere...";
      if (!carroEntrada && !carroSalida) {
        estado = LIBRE;
      }
      break;
  }

  actualizarLCD(mensajeLCD);

  // Enviar datos a ThingSpeak cada 20 segundos sin pausar el programa
  if (millis() - ultimoEnvioTS >= INTERVALO_TS) {
    ultimoEnvioTS = millis();
    enviarDatosThingSpeak();
  }

  delay(100);
}