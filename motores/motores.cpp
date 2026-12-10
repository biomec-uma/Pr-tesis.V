#include <Arduino.h>
#include <Wire.h>      //Comunicación I2C para el INA219
#include <Adafruit_INA219.h>    // Librería oficial del sensor INA219
#include <SPI.h>          //SPI y SD bibliotecas para exportación a tarjeta sd de fichero csv
#include <SD.h>
#include <LittleFS.h>    //Biblioteca para guardar el archivo csv o cualquier dato dentro de la memoria flash interna de la ESP32




//----------------------------------------------------
//Asignación de pines del DRV8833 y constantes  (Motor 1 según Esquema2.jpeg y ESP32)
//----------------------------------------------------

#define MOTOR1_AIN1 25   //Pin de control AIN1  (GPIO25)
#define MOTOR1_AIN2 26   //Pin de control AIN2  (GPIO26)
#define POT_PIN 34 // GPIO34 (Entrada analógica ADC1 para el potenciómetro)

#define SD_CS 5  //Pin chip select para el lector SD en caso de usar el método 2 de exportación a csv
File archivoCSV;



//Para el método 3. de exportación de archivos csv

const char* ARCHIVO_CSV = "/lecturas_motor.csv";    // Nombre del archivo con extensión .csv en la raíz del sistema de archivos


//Calibración del potenciómetro

const int POT_ADC_MIN = 100;
const int POT_ADC_MAX = 4096;
const float ANGULO_MIN = 0.0;
const float ANGULO_MAX = 30.0;


//Nota: El pin SLP está conectado a 5V en el esquema para estar siempre activo

//----------------------------------------
// Configuración del sensor INA219 (Esquema1.jpeg)
//----------------------------------------

//Dirección I2C por defecto es 0x40 (Jumpers A0 y A1 sin soldar) 


Adafruit_INA219 ina219_1(0x40);  //Sensor INA219

//Handlers de las tareas de FreeRTOS

TaskHandle_t TareaMotor;
TaskHandle_t TareaSensor;


//Variable global compartida para la posición actual (vólatil para acceso concurrente)
volatile float posicionActualGrados = 0.0;

//--------------------------------
//           TAREAS    
//-------------------------------


//TAREA 1 (Núcleo 0) : Lectura continua de posición y sensores

void tareaLecturaSensores(void * pvParameters){

      Serial.print("Tarea de Lectura ejecutandose en el Núcleo: ");
      Serial.println(xPortGetCoreID());
      
      for(;;){

          //1. Leer la posición del potenciómetro

          posicionActualGrados = leerPosicionGrados();

          //2. Leer la corriente del INA219

          float corriente_mA = ina219_1.getCurrent_mA();
          float voltajeBus_V = ina219_1.getBusVoltage_V();
          float shunt_mV = ina219_1.getShuntVoltage_mV();
          unsigned long tiempo_ms = millis();


          //3. Imprimir reporte en tiempo real

          Serial.printf("[NÚCLEO %d] Tiempo: %lu ms | Posición: %.1f ° | Corriente: %.1f mA | Voltaje: %.2f V | Voltaje Shunt: %.2f mV \n",
                        xPortGetCoreID(), tiempo_ms, posicionActualGrados, corriente_mA, voltajeBus_V, shunt_mV);
                        

          // 3.2 Imprimir reporte para exportar a CSV: (Descomentar las 2 líneas de abajo y comentar las 2 de arriba si es el caso ) 

          /*
               Serial.printf("%lu,%.1f,%.1f,%.2f,%.2f\n",
                        xPortGetCoreID(), tiempo_ms, posicionActualGrados, corriente_mA, voltajeBus_V, shunt_mV);
          
          */
         
           

          // Pausa de 100 ms entre lecturas (evita saturar el bus y alimenta el watchdog)

          vTaskDelay(pdMS_TO_TICKS(100));



          /*CÓDIGO DEL BUCLE INFINITO SI SE USA EL MÉTODO 3 DE EXPORTACIÓN CSV

            posicionActualGrados = leerPosicionGrados();
            float corriente_mA = ina219_1.getCurrent_mA();
            float voltajeBus_V = ina219_1.getBusVoltage_V();
            float shunt_mV = ina219_1.getShuntVoltage_mV();
            unsigned long tiempo_ms = millis();
            
            
            //Guardar fila de datos en la flash interna en formato CSV

            guardarEnFlashCSV(tiempo_ms, posicionActualGrados, corriente_mA, voltajeBus_V, shunt_mV);

            
            //Opcional: mostrar configuración corta por monitor serie

            Serial.printf("[CSV GUARDADO] %lu, %.1f, %.1f, %.2f\n",
                                tiempo_ms, posicionActualGrados, corriente_mA, voltajeBus_V, shunt_mV);

            
           // Guardar cada 500 ms (ajustable según la duración de la prueba)

           vTaskDelay(pdMS_TO_TICKS(500));
           
            
          */
      }

    
}



//TAREA 2 (Núcleo 1): Control del motor DRV8833

void tareaControlMotor(void * pvParameters){

        Serial.print("Tarea de Motor ejecutandose en el Núcleo: ");
        Serial.println(xPortGetCoreID());

        
        for(;;){

           
          //------------------------------
          // A) Giro en Marcha Adelante (Forward) con Velocidad PWM
          //------------------------------

            Serial.println("\n--> [MOTOR Core 1] Giro Adelante");
            analogWrite(MOTOR1_AIN2, 0);  //AIN2 a GND
            analogWrite(MOTOR1_AIN1, 180);   //Señal PWM en AIN1 (0-255)
            //ledcWrite(0, 180);     //Otra forma de aplicar PWM, preferible no usar 
            vTaskDelay(pdMS_TO_TICKS(3000));  // Esperar 3 segundos sin bloquear la lectura


          //------------------------------------------
          // B) Frenado / Parada del motor
          //-----------------------------------------

            Serial.println("\n--> Parando [MOTOR Core 1]");
            //ledcWrite(0, 0); Preferible no usar este método
            analogWrite(MOTOR1_AIN2, 0);  //AIN2 a GND
            analogWrite(MOTOR1_AIN1, 0); 
            vTaskDelay(pdMS_TO_TICKS(1500));

          // Serial.print("Posición del motor: "); Serial.println(analogRead(MOTOR1_POSICION));

        

         //------------------------------------------
         // C) Giro en Reversa (reverse)
         //------------------------------------------

            Serial.println("\n--> Reversa [MOTOR Core 1]");
            analogWrite(MOTOR1_AIN1, 0);     //AIN1 a GND
            analogWrite(MOTOR1_AIN2, 255);     //PWM máximo en AIN2
            vTaskDelay(pdMS_TO_TICKS(1500));


         //------------------------------------------
         // D) Para del giro en Reversa 
         //------------------------------------------

           Serial.println("\n--> Parada Reversa [MOTOR Core 1]");
           analogWrite(MOTOR1_AIN1, 0);
           analogWrite(MOTOR1_AIN2, 0);
           vTaskDelay(pdMS_TO_TICKS(2000));
        }

}

void setup(){
     
    Serial.begin(115200);
    while(!Serial) { delay(10);}
     
    Serial.println("=== Inicializando Sistema de Motor y Sensores ===");
    
    //1. Configurar pines del controlador DRV8833 como salidas

    pinMode(MOTOR1_AIN1, OUTPUT);
    pinMode(MOTOR1_AIN2, OUTPUT);
    
    //Detener el motor al inicio

    analogWrite(MOTOR1_AIN1, 0);
    analogWrite(MOTOR1_AIN2, 0);

    
    //2. Inicializar el sensor de corriente INA219 con I2C

    if (!ina219_1.begin()){
 
        Serial.println("Error: No se pudo encontrar el sensor INA219 (0x40)");
        while(1) { delay(10); } //Detener ejecución si falla la comunicación I2C
    }
    Serial.println("INA219 Detectado Correctamente.");

    //ina219_1.setCalibration_32V_2A();
    ina219_1.setCalibration_32V_1A();
    //ina219_1.setCalibration_16V_400mA();
    

    Serial.println("Tiempo_ms, Posicion_deg, Corriente_mA, Voltaje_V, Voltaje_Shunt_mV");   //Se imprime la cabecera csv una sola vez al arrancar

    

    //Creación de la tarea de sensores en el NÚCLEO 0

    xTaskCreatePinnedToCore(

        tareaLecturaSensores,   //Función de la tarea
        "TareaSensores",        //Nombre de la tarea
        4096,                   //Tamaño de la pila (Stack Size en Bytes)
        NULL,                   // Parámetros de entrada
        1,                      // Prioridad (1 = normal)
        &TareaSensor,            // Handle de la tarea
        0                       // Núcleo 0        
    );


    //Creación de la tarea de control del motor en el NÚCLEO 1
    
    xTaskCreatePinnedToCore(

        tareaControlMotor,    //Función de la tarea
        "TareaMotor",         //Nombre de la tarea
        4096,                 //Tamaño de la pila
        NULL,                 //Parámetros de entrada
        1,                    //Prioridad
        &TareaMotor,           //Handle de la tarea
        1                     //NÚCLEO 1
    );

    //-------------------------------------
    //     EXPORTACIÓN A FICHERO CSV
    //-------------------------------------


    //1. Método de exportación desde el puerto serie a la PC
    //En task 1 se añade unsigned long tiempo_ms = millis() y se incluye en el reporte en tiempo real, Serial.printf(....., tiempo_ms)

}



void loop(){

      //El loop principal queda libre ya que las tareas corren independientemente en sus núcleos
      vTaskDelay(pdMS_TO_TICKS(1000));

   /*  Descomentar este código si se quiere guardar el csv en la flash de la ESP

       if (Serial.available()) {
            char cmd = Serial.read();
            if (cmd == 'R' || cmd == 'r') {
                vTaskSuspend(TareaSensor); // Pausa lecturas mientras lee el archivo
                leerArchivoCSV();
                vTaskResume(TareaSensor);
            } else if (cmd == 'D' || cmd == 'd') {
                vTaskSuspend(TareaSensor);
                LittleFS.remove(ARCHIVO_CSV);
                inicializarFlashCSV();
                Serial.println("CSV reiniciado.");
                vTaskResume(TareaSensor);
            }
        }
        vTaskDelay(pdMS_TO_TICKS(100));
       }
        
    */
        
}



// =============== FUNCIONES AUXILIARES ====================




//-------------------------------------------------
// Función para Leer Tensión y Corriente del INA219
//-------------------------------------------------

void leerSensorINA219(){

       //Esta función es del código anterior, en este la tarea de control del motor ya se hace cargo de leer los sensores, por lo que no se debe usar
       //Si se va a usar esta función, hay que hacer que no se ejecuten las tareas y que la ESP trabaje de forma secuencial


       float busVoltage_V = ina219_1.getBusVoltage_V();    //Tensión en la carga
       float shuntVoltage_mV = ina219_1.getShuntVoltage_mV(); // Caída de tensión en R0.1
       float current_mA = ina219_1.getCurrent_mA();   //Corriente en miliamperios
       float loadVoltage_V = busVoltage_V + (shuntVoltage_mV / 1000.0);
       
       Serial.println("--- Lectura INA219 ---");
       Serial.print("Voltaje de Bus: "); Serial.print(busVoltage_V); Serial.println(" V");
       Serial.print("Voltaje Shunt: "); Serial.print(shuntVoltage_mV); Serial.println(" mV");   
       Serial.print("Voltaje en Carga: "); Serial.print(loadVoltage_V); Serial.println( "V");
       Serial.print("Corriente Consumo: "); Serial.print(current_mA); Serial.println(" mA");
       
}


//---------------------------------------------------
// Función auxiliar para leer la posición del motor
//---------------------------------------------------

float leerPosicionGrados(){

     long sumaADC = 0;
     const int muestras = 8;
     for(int i = 0; i < muestras; i++){

          sumaADC += analogRead(POT_PIN);
          delayMicroseconds(100);
     }
     
     float promedioADC = (float)sumaADC / muestras;

     if(promedioADC < POT_ADC_MIN) promedioADC = POT_ADC_MIN;
     if(promedioADC > POT_ADC_MAX) promedioADC = POT_ADC_MAX;

     return (promedioADC - POT_ADC_MIN) * (ANGULO_MAX - ANGULO_MIN) / (POT_ADC_MAX - POT_ADC_MIN) + ANGULO_MIN;
    
}


// -------- EXPORTACIÓN A FICHERO CSV --------
// 2. Método de almacenamiento autónomo en tarjeta sd
//---- Funciones auxiliares para este método---------


void inicializarSD(){

    if(!SD.begin(SD_CS)){

        Serial.println("Error al inicializar la tarjeta SD");
        return;
        
    }
   

    //Abrir o crear archivo y escribir encabezados si es nuevo

    archivoCSV = SD.open("/lecturas_motor.csv", FILE_APPEND);
    if(archivoCSV){

        if(archivoCSV.size() == 0){

             archivoCSV.println("Tiempo_ms, Posicion_deg, Corriente_mA, Voltaje_V, Voltaje_Shunt_mV");
        }
        archivoCSV.close();
    }
}


void guardarLecturaSD(unsigned long tiempo, float pos, float corriente, float voltaje, float voltaje_shunt){

      archivoCSV = SD.open("/lecturas_motor.csv", FILE_APPEND);
      if(archivoCSV){

          archivoCSV.printf("%lu,%.1f,%.1f,%.2f, %.2f\n", tiempo, pos, corriente, voltaje, voltaje_shunt);
          archivoCSV.close(); //Cerrar asegura que los datos se escriban físicamente en la memoria
      }    
}

// -------- EXPORTACIÓN A FICHERO CSV --------
// 3. Método de almacenamiento autónomo en la memoria flash de la ESP32
//---- Funciones auxiliares para este método---------


void inicializarFlashCSV(){

     //Montar el sistema de archivos (y  formatear si no estuviera preparado)
     if(!LittleFS.begin(true)){

         Serial.println("Error al montar el sistema de archivos.");
         return;
     }

     Serial.println("Memoria flash (LittleFS) iniciada.");

     //Si el archivo es nuevo (tamaño 0), escribimos la línea de encabezado de columnas

     File archivo = LittleFS.open(ARCHIVO_CSV, FILE_APPEND);
     if(archivo){

          if(archivo.size() == 0){

                 archivo.println("Tiempo_ms, Posicion_deg, Corriente_mA, Voltaje_V, Voltaje_Shunt_mV");
                 
          }
          archivo.close();
        
     }
}


void guardarEnFlashCSV(unsigned long tiempo, float pos, float corriente, float voltaje, float voltaje_shunt){


             File archivo = LittleFS.open(ARCHIVO_CSV, FILE_APPEND);
             
             if(!archivo){

                Serial.println("Error al abrir el archivo CSV para escritura.");
                return;
             }

             //Formato CSV: Valor1, Valor2, Valor 3, Valor 4

             archivo.printf("%lu, %.1f, %.1f, %.2f, %.2f\n", tiempo, pos, corriente, voltaje, voltaje_shunt);

             //Cerrar el archivo garantiza la persistencia física en la flash

             archivo.close();

}


void leerArchivoCSV(){

      File archivo = LittleFS.open(ARCHIVO_CSV, FILE_READ);
      if(!archivo){

        Serial.println("Error al abrir el archivo CSV.");
        return;
      }

      Serial.println("-----\n COMIENZO DEL ARCHIVO CSV ------");
      while(archivo.available()){

          Serial.write(archivo.read());
      }

      archivo.close();
      Serial.println("---- FIN DEL ARCHIVO CSV ---\n");
    
}







    