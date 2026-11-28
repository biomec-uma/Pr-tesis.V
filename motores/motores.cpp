#include <Wire.h>      //Comunicación I2C para el INA219
#include <Adafruit_INA219.h>    // Librería oficial del sensor INA219


//----------------------------------------------------
//Asignación de pines del DRV8833  (Motor 1 según Esquema2.jpeg)
//----------------------------------------------------

#define MOTOR1_AIN1 25   //Pin de control AIN1  (GPIO25)
#define MOTOR1_AIN2 26   //Pin de control AIN2  (GPIO26)
#define MOTOR1_POSICION 34 //Pin de posicion (GPIO34)

//Nota: El pin SLP está conectado a 5V en el esquema para estar siempre activo

//----------------------------------------
// Configuración del sensor INA219 (Esquema1.jpeg)
//----------------------------------------

//Dirección I2C por defecto es 0x40 (Jumpers A0 y A1 sin soldar) 

Adafruit_INA219 ina219_1(0x40);


void setup(){

    Serial.begin(115200);
    while(!Serial) { delay(10);}
     
    Serial.println("=== Inicializando Sistema de Motor y Sensores ===");
    
    //1. Configurar pines del controlador DRV8833 como salidas

    pinMode(MOTOR1_AIN1, OUTPUT);
    pinMode(MOTOR1_AIN2, OUTPUT);
    pinMode(MOTOR1_POSICION, INPUT);

    //Detener el motor al inicio

    analogWrite(MOTOR1_AIN1, 0);
    analogWrite(MOTOR1_AIN2, 0);

    
    //2. Inicializar el sensor de corriente INA219

    if (!ina219_1.begin()){
 
        Serial.println("Error: No se pudo encontrar el sensor INA219 (0x40)");
        while(1) { delay(10); } //Detener ejecución si falla la comunicación I2C
    }
    Serial.println("INA219 Detectado Correctamente.");

}


void loop(){

        //------------------------------
        // A) Giro en Marcha Adelante (Forward) con Velocidad PWM
        //------------------------------

        Serial.println("\n--> Giro Adelante (Velocidad Media)");
        analogWrite(MOTOR1_AIN2, 0);  //AIN2 a GND
        analogWrite(MOTOR1_AIN1, 180);   //Señal PWM en AIN1 (0-255)
        delay(2000);

        Serial.print("Posición del motor: "); Serial.println(analogRead(MOTOR1_POSICION));

        //Leer y mostrar datos de consumo del sensor INA219

        leerSensorINA219();

        

        //------------------------------------------
        // B) Frenado / Parada del motor
        //-----------------------------------------

        Serial.println("\n--> Parando Motor");
        analogWrite(MOTOR1_AIN2, 0);  //AIN2 a GND
        analogWrite(MOTOR1_AIN1, 0); 
        delay(1000);

        Serial.print("Posición del motor: "); Serial.println(analogRead(MOTOR1_POSICION));

        

        //------------------------------------------
        // C) Giro en Reversa (reverse)
        //------------------------------------------

        Serial.println("\n--> Giro en Reversa (Velocidad Maxima)");
        analogWrite(MOTOR1_AIN1, 0);     //AIN1 a GND
        analogWrite(MOTOR1_AIN2, 255);     //PWM máximo en AIN2
        delay(2000);

        Serial.print("Posición del motor: "); Serial.println(analogRead(MOTOR1_POSICION));

        
        //Leer datos de consumo durante el giro inverso
        leerSensorINA219();

        
        //Detener motor antes del siguiente ciclo

        analogWrite(MOTOR1_AIN1, 0); 
        analogWrite(MOTOR1_AIN2, 0); 
        delay(3000);
        Serial.print("Posición del motor: "); Serial.println(analogRead(MOTOR1_POSICION));
        
}

//-------------------------------------------------
// Función para Leer Tensión y Corriente del INA219
//-------------------------------------------------

void leerSensorINA219(){

       float busVoltage_V = ina219_1.getBusVoltage_V();    //Tensión en la carga
       float shuntVoltage_mV = ina219_1.getShuntVoltage_mV(); // Caída de tensión en R0.1
       float current_mA = ina219_1.getCurrent_mA();   //Corriente en miliamperios
       float loadVoltage_V = busVoltage_V + (shuntVoltage_mV / 1000.0);
       
       Serial.println("--- Lectura INA219 ---");
       Serial.print("Voltaje de Bus: "); Serial.print(busVoltage_V); Serial.println(" V");
       Serial.print("Voltaje Shunt: "); Serial.print(shuntVoltage_mV); Serial.println(" V");   
       Serial.print("Voltaje en Carga: "); Serial.print(loadVoltage_V); Serial.println( "V");
       Serial.print("Corriente Consumo: "); Serial.print(current_mA); Serial.println(" mA");
       
}
