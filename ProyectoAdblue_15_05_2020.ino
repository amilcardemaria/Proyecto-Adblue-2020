/* 
 * Fecha:  14 de mayo 2020
 * prototipo de envio de msm de sensor de Adblue
 * con agenda de 3 numeros
 * guardado en eeprom de mensajes no enviados
 * Seleccion de periodo de muestreo
 */
#include <Time.h>
#include <TimeLib.h>
#include <SoftwareSerial.h>
#include <avr/pgmspace.h> // PROGMEN
#include <string.h>
#include <EEPROM.h>
//--  Configuracion de pines ----------------
int ad_blue = A0;
int luz = A2;
int rele = A3;
int audio = A4;
enum alarma{ninguna, luz_piloto, relay}; // falta audio

//----------------------------------------------
//Variables dependientes del sensado del adblue.
int32_t litros = 0;
uint32_t lectura = 0;

// Variables de tiempo--------------------------
int ano = 0;
int mes = 0;
int dia = 0;
int hora = 0;
int minuto = 0;
int segundo = 0;
char bufferFechaHora[21];
time_t t_sms;

//----------------------- banderas-------------------------------
boolean gprs = false;
boolean hora_red = false;
boolean hora_set = false;

//-------variable tiempo de muestreo dispositivo----------------
unsigned long check = 0;
unsigned long ultimo_check = 0;
unsigned long periodo = 0;

//#######################   Sim900 ###############################################
//
SoftwareSerial SIM900(2,3); //Configura puerto serial para el SIM900
char caracter_entrante = 0; //Variable que guarda caracteres desde el SIM900
char respuesta[100];
char respuestabeta[100];
char agenda[3][10] = {"938626376" , "988469279", "998959395"}; //Array con los numeros autorizados
char tramanueva[12];
char real_sms[161];

//---------------------------- Codigo AT -------------------------------------
enum CODIGO_AT {ok, at, net, reg, sms_text, local_time, enviar_a, sms_serie};

const char c0[] PROGMEM = "OK";
const char c1[] PROGMEM = "AT";
const char c2[] PROGMEM = "AT+CREG?";
const char c3[] PROGMEM = "+CREG: 0,1";
const char c4[] PROGMEM = "AT+CMGF=1\r";
const char c5[] PROGMEM = "AT+CLTS=1";
const char c6[] PROGMEM = "AT+CMGS=\"";
const char c7[] PROGMEM = "AT+CNMI=2,2,0,0,0\r";
//---- apendices -------
const char c8[] PROGMEM = "Agregar";
const char c9[] PROGMEM = "CCLK:";
const char c10[] PROGMEM = "+CREG: 0,1";
const char c11[] PROGMEM = "AT+CPIN=\"0334\"";
const char c12[] PROGMEM = "RING";
const char c13[] PROGMEM = "AT+CLIP=1\r";

const char* const comando_at[] PROGMEM = {  c0, c1, c2, c3, c4, c5, c6, c7, c8, c9, c10, c11, c12, c13};

char buffer[60];    // para pasar comandos y respuestas
//--------------- Funciones --------------------------
void alarma_sonora(int veces);
 
//############## ####### ###### ###### ##  ## ######  ###############
//############## ###     ##       ##   ##  ## ##  ##  ###############
//##############   ###   ######   ##   ##  ## ######  ###############
//##############     ### ##       ##   ##  ## ##      ###############
//############## ####### ######   ##   ###### ##      ###############
void setup() {  
  
  Serial.begin(9600);
  SIM900.begin(9600); //velocidad del puerto serie para el SIM900

  pinMode(luz, OUTPUT);
  pinMode(audio, OUTPUT);
  pinMode(rele, OUTPUT);
  
  iniciador_sim(); // inicia la tarjeta sim con configuraciones
  leer_hora_eeprom();

  ultimo_check = 0;
  //ultimo_check = millis();
  actualizador_tiempo_captura_muestra();
  alarma_sonora(2);
}

//*************** **     ****** ****** ****** *************************
//*************** **     **  ** **  ** **  ** *************************
//*************** **     **  ** **  ** ****** *************************
//*************** ****** **  ** **  ** ***    *************************
//*************** ****** ****** ****** ***   **************************

void loop() {
  
  check = millis();
  if(check - ultimo_check > periodo)
  {
    ultimo_check = check;
    preparar_sms_beta();
  }
  menu();
}

//--------------------------------------------
// Funciones para tomar la data y enviar el mensaje
/*  
 *   Esta funcion es el corazon del envio de mensaje, llama a todas las funciones
 *   involucradas y se encarga de decidir sobre el envio de mensajes
 */
void preparar_sms_beta(){
  save_data();                     // Toma una muestra y la guarda en tramanueva
  incrementa_contador_muestras();  // Guarda trama nueva en la eeprom e incrementa el contador de muestras;
  gprs = verificador_estado_red(); // Verifica si es posible enviar mensaje al enviar comando CREG?
  if (contador_muestras() > 11 ){  // si se ha llenado el mensaje se envia
    actualizar_con_eeprom(0);      // pasamos datos a real_sms 
    enviar_sms_fecha_litros();     // enviamos
    inicializa_contador_muestras();// iniciamos el contador 
  }
  if (contador_muestras() == 0 ){
    memset( real_sms, '\0', 161);  // Inicializa el string
  }
  enviar_sms_no_enviados();      // envia los mensajes pendientes
}

/*
 * Este metodo toma un dato toma la hora y 
 * lo guarda en tramanueva
 */
void save_data(){
  actualizar_Hora();
  actualizar_fecha_eeprom();
  uint32_t litros_sensado = leer_sensor();
  memset(tramanueva, '\0', 13); // Inicializa el string
  char buff[13];
  memset(buff, '\0', 13); // Iniializa el string
  dtostrf(ano,2,0,buff);
  strcat( tramanueva, buff);
  dtostrf(mes,2,0,buff);
  strcat( tramanueva, buff);
  dtostrf(dia,2,0,buff);
  strcat( tramanueva, buff);
  dtostrf(hora,2,0,buff);
  strcat( tramanueva, buff);
  dtostrf(minuto,2,0,buff);
  strcat( tramanueva, buff);
  dtostrf(litros_sensado,2,0,buff);
  strcat( tramanueva, buff);
  //delay(5000);      
}

/*
 * Este metodo actualiza la eeprom con 
 * tramanueva e incrementa en el valor de muestras
 */
void incrementa_contador_muestras()
{  
  byte muestras = contador_muestras();
  int pieinicio = muestras * 12 + 1;
  for(int t=0; t < 12; t++)
  {
    EEPROM.update(pieinicio+t,tramanueva[t]);
  }
  EEPROM.write( 0, muestras + 1);
}

// esta funcion se encarga de buscar en la agenda los numeros
// Fabricar los comandos AT que enviarán el mensaje y enviar 
// el mensaje guardado en real_sms
void enviar_sms_fecha_litros(){ //  enviar mensaje de fecha y litros
  if(gprs != false){
  char comando[22];  
    for (int i = 0; i < 2; i++)
    {      
      strcpy_P(buffer, (char*)pgm_read_word(&(comando_at[ enviar_a ])));
      strcpy (comando, buffer);
      strcat (comando, agenda[i]);
      strcat (comando , "\"");
      SIM900.println(comando); //Numero
      Serial.println(comando);                       
      delay(1000);  
      Serial.println(real_sms);
      SIM900.print(real_sms);                 
      delay(100);
      SIM900.println((char)26);//Comando de finalizacion ^Z
      Serial.println((char)26);
      delay(100);
      SIM900.println();
      while (SIM900.available() > 0){
          Serial.write(SIM900.read());
          delay(200);
      }
      delay(5000); // Esperamos un tiempo para que envÃ­e el SMS
      Serial.println("SE ENVIO EL MENSAJE");
      alarma_sonora(1);
      while (SIM900.available() > 0){
          Serial.write(SIM900.read());
          delay(200);
      }
        
    }
  }else{
      int nmne = contador_nmne(); //nmne significa numero mensajes no enviados
      byte muestras = contador_muestras(); 
      int pieinicio = (muestras * 12 + 1) + (nmne * 144); //direccion de inicio, en donde se registran nuevas muestras muestras no enviadas 
      for(int i = 0; i < 144; i++)
      {
        EEPROM.update(pieinicio + i, EEPROM.read(i+1));
      }
      incrementador_contador_nmne();
      actualizador_tiempo_captura_muestra();      
      Serial.println("NO SE A LOGRADO ENVIAR EL MENSAJE, NO HAY RED");
   }
}

/*
 * esta funcion entrega la cantidad numerica de numero de muestras realizadas y almacenadas en la memoria de la EEPROM
 */
int contador_muestras(){
  return EEPROM.read(0);
}
/*
 * entrega la cantidad numerica de numero de mensajes no enviados almacenados en la memoria EEPROM
 */
int contador_nmne(){
  return EEPROM.read(1023);
}

/* 
 * Envia los mensajes que estan pendientes de envio 
 * guardando uno por uno los mensjaes en real_sms
 * e invocando la funcion de envio
 */
void enviar_sms_no_enviados(){
  if(contador_nmne() > 0 && gprs)
  {
    int nmne = contador_nmne();
    for (int i = 1; i <= nmne; i++)
    {      
      actualizar_con_eeprom(i);
      enviar_sms_fecha_litros();
    }
    EEPROM.write(1023,0);
  }
}
/* 
 *  Incrementa el numero de mensajes pendientes por enviar
 *  y evita el desbordamiento del contador de mensajes no enviados
 *  a 6
 */
void incrementador_contador_nmne(){
  int nmne;
  nmne = contador_nmne();
  if (nmne < 6 ) // garantizo que no se desborde
    EEPROM.write( 1023,nmne + 1);
}

/*
 * Esta funcion inicializa a 0 la cantidad numerica de muestras realizadas en la memoria EEPROM
 */
void inicializa_contador_muestras(){
  EEPROM.write(0,0);
}

/*
 * Esta funcion o metodo sirve para leer los datos de la eeprom
 * y guardar dichos datos en el array real_sms 
 */
void actualizar_con_eeprom(int M){
  if(EEPROM.read(0) > 12)
    {
      EEPROM.write(0,0);
      //ojo enviar mensaje
    }else{
      memset(real_sms,'\0', 161);
      //int sample = contador_muestras();
      //byte muestras = contador_muestras();
      for (int i = 0; i < 12; i++){
        int pieinicio = (i * 12 + 1) + (M * 144);
        for (int j = 0; j < 12; j++){
          real_sms[j+i*13] =  EEPROM.read(pieinicio + j);
        }
        real_sms[12+i*13] = '.';
      }
      
      for(int i = 1; i <= 12 * 13; i++)
        {
          //real_sms[i-1] = EEPROM.read(i);
          Serial.print(real_sms[i-1]);
        }
        Serial.println("--");
    }
}

//-----------------------------------------------------------------------
// Funciones de las alarmas
void alarma_sonora(int veces){
  for (int i = 0; i < veces; i++){
    digitalWrite(audio,1);  
    delay(10);
    digitalWrite(audio,0);
    delay(100);  
  } 
}

void encender_alarmas(){
  alarma tipo;
  if (litros < 2) tipo = relay;
  else if (litros < 7) tipo = luz_piloto;
  else tipo = ninguna;
  switch(tipo){
    case ninguna:
     // Serial.println(" --- se apagan todas las alarmas --- ");
      digitalWrite(rele,0);
      digitalWrite(luz,0);
      break;
    case luz_piloto:
      //Serial.println(" ----- se enciende luz piloto ------ ");
      digitalWrite(luz,1);
      break;
    case relay:
      //Serial.println(" ------- se activa el rele --------- ");
      digitalWrite(rele,1);
      break;
  }
}
//----------------------------------------
//*********************************************************/
//-------------------------------------------
// Funciones del sensado de Ad-blue
/*
 * Este metodo toma mil lecturas analogicas 
 * del sensor de Adblue las suma y las retorna
 * se afecta por la varieble periodo de muestreo
 * que es el tiempo que tarda en segundos en tomar las 
 * 1000 muestras
 */
uint32_t mil_lecturas(){
  uint32_t total = 0;
  for (int i = 0; i < 1000; i++){
    int sensorValue = analogRead(ad_blue);
    total += sensorValue;
  }
  return total;
}

/*
 * Este metodo toma un promedio de mil valores
 * y lo adecua a un valor en litros.
 */
uint32_t  leer_sensor(){
  uint32_t sensorValue = mil_lecturas();
  uint32_t litros_sensor = 0;
  if( sensorValue > 87000)
   {
    sensorValue = sensorValue/1000;
    litros_sensor = (sensorValue-87)/25;  
    return litros_sensor;
   }
  else 
   {
     return litros_sensor;
   }
}

//-------------------------------------------
// Funciones de la hora
// deberia verificar la bandera de la hora
void actualizar_Hora() { // Actualiza la trama de hora
  time_t t = now();
  ano = year(t);
  if ( ano > 2000 ) ano = ano-2000;
  else ano = ano -1900;
  mes = month(t);
  dia = day(t);
  hora = hour(t);
  minuto = minute(t) ;
  segundo = second(t);
}

/*
 * Este metodo ejecuta el comando at AT+CCLK? y consulta la hora de la red
 * adicionalmente setea el tiempo del arduino
 */
void enviarAT_Hora() // solicitar hora de red
{
  while ( SIM900.available() > 0) SIM900.read(); // Limpia el buffer de entrada
  SIM900.println(F("AT+CCLK?\r")); // Envia el comando AT del tiempo
  delay(1000);
  if (recibe_SMS())
  {
    chequea_SMS();
    if (hora_red)
    {
      char bufferDigito [3];
      int k;
      for (int j = 0; j < 6; j++)
      {
        k = j * 3;
        for (int i = 0; i < 2; i++)
        {
          bufferDigito[i] = bufferFechaHora[k + i];
        }
        bufferDigito[2] = '\0';
        switch (j + 1)
        {
          case 1:
            ano = atoi(bufferDigito);
            break;
          case 2:
            mes = atoi(bufferDigito);
            break;
          case 3:
            dia = atoi(bufferDigito);
            break;
          case 4:
            hora = atoi(bufferDigito);
            break;
          case 5:
            minuto = atoi(bufferDigito);
            break;
          case 6:
            segundo = atoi(bufferDigito);
            break;
        }
        setTime(hora, minuto, segundo, dia, mes, ano );
        leer_hora_eeprom();
        t_sms =  now();
      }
    }  
  }
}

bool recibe_SMS() // Recibe mensaje de texto.
{
  memset(respuesta, '\0', 100); // Inicializa el string
  bool recepcion = 0;
  int x = 0;
  while (SIM900.available() > 0)  {
    recepcion = 1;
    caracter_entrante = SIM900.read(); //Guardamos el carÃ¡cter del GPRS
    if (x < 99) { //Comprueba que no haya desbordamiento en la capacidad del buffer
        respuesta[x] = caracter_entrante;
        x++;
    }   
  }
  return recepcion;
}

// recibe el mensaje despues de CCLK y lo guarda en bufferfechahora
void chequea_SMS() {
  char * hora;
  strcpy_P(buffer, (char*)pgm_read_word(&(comando_at[9])));
  hora = strstr (respuesta,buffer); // <-- aqui se determina que clase de mensaje llego
  if (hora){
    strncpy ( bufferFechaHora, hora+7, 20 );
    Serial.println(bufferFechaHora);
    hora_red = true;
  }
}

//---------------------------------------------------
// Funciones aprobadas del modulo sim900
bool comunica_AT(){ // inutil
  if ( enviar_AT( at, ok, 1000 ) == 1 ) return 1;
  Serial.println("encendido");
  return 0;
}

int enviar_AT(CODIGO_AT comando, CODIGO_AT resp_esperada, unsigned int tiempo) { // envia comando AT
  int x = 0;
  bool comprobacion = 0;
  unsigned long anterior;
  
  memset(respuesta, '\0', 100); // Inicializa el string
  delay(100);
  
  strcpy_P(buffer, (char*)pgm_read_word(&(comando_at[comando]))); // Copia en el buffer el comando
  while ( SIM900.available() > 0) SIM900.read(); // Limpia el buffer de entrada
  SIM900.println(buffer); // Envia el comando AT
  
  Serial.print("comando enviado: ");
  Serial.println(buffer);
  
  anterior = millis();
  // Espera una respuesta
  strcpy_P( buffer, (char*)pgm_read_word(&(comando_at[resp_esperada]))); // Copia en el buffer la respuesta esperada
  do {
    if (SIM900.available() != 0) { //si hay datos el buffer de entrada del UART lee y comprueba la respuesta
      if (x < 99) { //Comprueba que no haya desbordamiento en la capacidad del buffer
        respuesta[x] = SIM900.read();
        x++;
        Serial.print(x);
        Serial.print(" ");
        Serial.print(respuesta[x]);
      }
      if (strstr(respuesta, buffer) != NULL)
      {
        comprobacion = 1;
        Serial.print("comando recibido: ");
        Serial.println(respuesta);
      }
    }
  }  while ((comprobacion == 0) && ((millis() - anterior) < tiempo));   // Espera hasta tener una respuesta
  return comprobacion;
}


void iniciador_sim() { // Inicia el modulo GPRS
  delay(5000);
  gprs = verificador_estado_red();
  Serial.println();
  if(gprs == false)
  {
    Serial.println("el estado de la red es inhabilitado. ");
  }else{
  enviar_AT( sms_text, ok, 1000); //Selecciona el modo de texto para SMS (en vez del modo PDU)
  enviar_AT( local_time, ok, 1000); // habilita para obtener tiempo de la red
  enviar_AT(sms_serie, ok, 1000); //muestra los SMS recibidos por comunicacion serie
  Serial.println("-- ESTADO DE RED INICIADO --");
  enviarAT_Hora(); // ACTUALIZA CON HORA DE LA RED
  }
}
//--------------------------------------------------------------------------------------------

/*
 * Este funcion verifica el estado de red actual de la SIM800L
 */
boolean verificador_estado_red()
{
  boolean estado = false;
  int contador_recibidos = 0;
  while (contador_recibidos < 4 && estado == false) 
  {
     estado = enviar_AT( net,reg, 1000 );  //obtieniendo fecha de red con codigo AT+CCLK
     contador_recibidos ++;
  }
  return estado;
}
/*
 * Este funcion muestra la cantidad actual de muestras almancenadas en la memoria EEPROM
 */
void imprimimos_eeprom(){
  Serial.print("Numero de muestras: ");
  Serial.println(EEPROM.read(0));
  for( int i = 0; i < 84; i++) {
    Serial.print(i+1);
    Serial.print(": ");
    for(int j = 1; j <=12; j++){
      //Serial.print(i*12+j);
      //Serial.print(": ");
      Serial.print((char)EEPROM.read(i*12+j)); 
    }
    Serial.println();    
  }
  Serial.print("Numero de mensajes no enviados: ");
  Serial.println(EEPROM.read(1023));
}
/*
 * Este funcion limpia los datos almacenados en la memoria de EEPROM, omitiendo la direccion 0 y 1023.
 */
void limpiar_eeprom()
{
  for(uint16_t i=1; i < EEPROM.length()-1; i++)
  {
    EEPROM.write(i,255);
  }
}
/*
 * Este funcion muestra el ultimo registro de fecha registrado y almacenado en la memoria de la EEPROM
 */
void leer_eeprom()
{
  for(int i=1009; i <= 1015; i++)
  {
    Serial.print("direccion: ");
    Serial.print(i);
    Serial.print(" - valor: ");
    Serial.println(EEPROM.read(i));
  }
}
/*
 * Este funcion actualiza el ultimo registro de fecha almacenado en la memoria de la EEPROM
 */
void actualizar_fecha_eeprom()
{
  time_t t = now(); 
  int ano = year(t);  
  int ano_up = ano / 100;  
  int mes = month(t);
  int dia = day(t);
  int hora = hour(t);
  int minuto = minute(t) ;
  int segundo = second(t);
  if ( ano > 2000 ) ano = ano-2000;
  else ano = ano -1900;

  EEPROM.update(1009, ano_up); //direccion de inicio registro de fecha en la EEPROM
  EEPROM.update(1010, ano);
  EEPROM.update(1011, mes);
  EEPROM.update(1012, dia);
  EEPROM.update(1013, hora);
  EEPROM.update(1014, minuto);
  EEPROM.update(1015, segundo); // direccion de fin de registro de fecha en la EEPROM
}
/*
 * Este funcion actualiza progresivamente la fecha , 
 * en caso que la fecha se pierda, 
 * se seguira usando el ultimo registro fecha almacenado en la EEPROM.
 */
void leer_hora_eeprom()
{
  int bufferFechaHoraEEPROM[7];  
  int pieinicio = 1009; //indice de direccion de la memoria EEPROM
  for(int i=0; i < 7; i++)
  {
    bufferFechaHoraEEPROM[i] = EEPROM.read(pieinicio + i);
  }  
  //--------------------------------------------------------
  time_t actual = now(); //tiempo actual  
  //se actualiza la fecha actual del hardware arduino con el registro de fecha almancenado en la memoria de la EEPROM
  setTime(bufferFechaHoraEEPROM[4],bufferFechaHoraEEPROM[5],bufferFechaHoraEEPROM[6], bufferFechaHoraEEPROM[3],bufferFechaHoraEEPROM[2],bufferFechaHoraEEPROM[1]+bufferFechaHoraEEPROM[0]*100);
  //Asigna el tiempo almacenado en EEPROM a la variable tiempo_eeprom
  time_t tiempo_eeprom;  //tiempo eeprom
  tiempo_eeprom = now();
  /*
  este if comprueba que la fecha obtenida de la red, sea la fecha actual de la red, de no ser asi, se actualizara 
  la fecha de hardware arduino con el ultimo registro de fecha almacenado en la memoria EEPROM.
  */
  if ( actual > tiempo_eeprom) 
  {
    //Serial.println(" Hay que actualizar tiempo eeprom");
    setTime(actual);
    actualizar_fecha_eeprom();  
    hora_set = true;  
  }else{
    //Serial.println("Hay que actualizar tiempo actual con el ultimo registro de tiempo");
    hora_set = false;
  }
  //----------------------------------------------------------------
}
/*
 funcion para determinar el tiempo de captura de una nueva muestra
 con respecto al numero de mensajes no enviados
 */
void actualizador_tiempo_captura_muestra()
{
  int nmne = contador_nmne();
  if(nmne == 0){ 
    //periodo = 240000;   //<--- 4 min de tiempo para generar de una nueva muestra
    periodo = 180000;   //<--- 1 min de tiempo para generar de una nueva muestra
  }else if(nmne == 1){
    periodo = 360000;   //<--- 6 min de tiempo para generar de una nueva muestra
  }else if(nmne == 2){
    periodo = 480000;   //<--- 4 min de tiempo para generar de una nueva muestra
  }else if(nmne == 3){
    periodo = 600000;   //<--- 8 min de tiempo para generar de una nueva muestra
  }else if(nmne == 4){
    periodo = 960000;   //<--- 16 min de tiempo para generar de una nueva muestra
  }else if(nmne == 5){
    periodo = 1920000;  //<--- 32 min de tiempo para generar de una nueva muestra
  }else if(nmne == 6){
    periodo = 1920000;  //<--- 64 min de tiempo para generar de una nueva muestra
  }
}
/*
 Menu de pruebas y funcionamiento de funciones
 */
 
void menu(){
    byte dato;
   dato = Serial.read();
   switch(dato){
    case '1':
      Serial.print("selecciono 1: SELECCIONO ACTUALIZAR ESTADO DE BANDERA GPRS. ");
      gprs = !gprs;
      Serial.println(gprs);
      break;      
    case '3':
      Serial.println("selecciono 3: REALIZANDO CAPTURA DE MUESTRA. ");
      preparar_sms_beta();
      break;
    case '4':
      Serial.println("selecciono 4: lectura de  LA EEPROM: ");
      imprimimos_eeprom();
      break;    
            
    case '5':
      Serial.print("selecciono 5: CANTIDAD ACTUAL DE MUESTRAS EN LA EEPROM: ");
      Serial.println(contador_muestras());
      break;    
      
    case '6':
      Serial.println("selecciono 6: pido red ");
      enviar_AT( net,reg, 1000 );
      comunica_AT();
      break;
      
    case '7':
      Serial.println("modo debug");
      char llave[2];
      llave[0] = '\0';
      llave[1] = '\0';
      while(1)
      {
        if (Serial.available() > 0)
          if (Serial.readBytes(llave,1)){
            if (llave[0] == '$') break;
            SIM900.write(llave,1);     
          }          
          //
        if (SIM900.available() > 0)
          Serial.write(SIM900.read());
      }
      break;    
    case '8':
      Serial.print("selecciono 8: CANTIDAD ACTUAL DE NMNE: ");
      Serial.println(contador_nmne());
      break;
    case '9':
      Serial.println("selecciono 9: incrementa nmne: ");
      incrementador_contador_nmne();
      break;
    case 'a':
      Serial.println("selecciono a: borrar eeprom: ");
      limpiar_eeprom();
      break;
    case 'b':
      Serial.println("selecciono b: : inicializo valores");
      EEPROM.write(0,0);
      EEPROM.write(1023,0);
      break;
    case 'r':
      Serial.println("selecciono r: : LEER EEPROM: ");
      leer_eeprom();
      break;
    case 't':
      Serial.println("selecciono t: : imprimiendo la fecha actual: ");
      time_t tiempo;
      tiempo = now();
      Serial.print(year(tiempo));
      Serial.print(+ "/");
      Serial.print(month(tiempo));
      Serial.print(+ "/");
      Serial.print(day(tiempo));
      Serial.print(+ " ");
      Serial.print(hour(tiempo));
      Serial.print(+ ":");
      Serial.print(minute(tiempo));
      Serial.print(+ ":");
      Serial.print(second(tiempo));
      Serial.println("");
      break;
    case 'g':
      Serial.println("selecciono g: : LEER actualizar_fecha_eeprom(): ");
      actualizar_fecha_eeprom();// guardar la hora actual en la eeprom
      Serial.println("");
      break;
    case 'l':
      Serial.println("selecciono l: : LEER FECHA DE LA EEPROM Y ACTUALIZAR LA HORA CON ELLA. ");
      leer_hora_eeprom();
      Serial.println("");
      break;      
    case 'm':
      Serial.println("actualizo hora con red");
      enviarAT_Hora();
      Serial.println("");
      break;
   }  
}

