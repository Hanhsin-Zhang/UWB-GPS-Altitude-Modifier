/*
 * STM32 (Blue Pill) NMEA GPGGA 高度动态修改器 (硬件串口调试版)
 * 
 * [优化版] 
 * 改进了数据接收逻辑,将数据接收与处理解耦,以适应高波特率和高数据刷新率.
 * 采用状态机思想快速读取完整NMEA语句,避免在处理数据时丢失串口输入.
 * 
 * GPS 通信: Serial1 (PA9, PA10) @ 115200 baud
 * 调试输出: Serial2 (PA2)       @ 115200 baud
 */

// --- 配置参数 ---
const float a = -1.0; // 比例因子
const float b = 0.0;  // 偏移量

#define GPS_BAUD 57600

// 定义串口
HardwareSerial Serial1(PA10, PA9);
HardwareSerial Serial2(PA3, PA2);
#define GpsSerial Serial1
#define DebugSerial Serial2

// --- [改进点 1] 增加缓冲区大小并添加状态变量 ---
#define NMEA_BUFFER_SIZE 256  // 增加缓冲区大小以应对可能更长的NMEA语句
char nmeaSentence[NMEA_BUFFER_SIZE];
volatile bool sentenceReady = false; // volatile关键字确保变量在主循环和中断中正确访问

// 函数声明
void readGpsData();
void processNmeaSentence(const char* sentence);
byte calculateChecksum(const char* sentence);

void setup() {
  DebugSerial.begin(115200);
  delay(100);
  DebugSerial.println("\n\n[DEBUG] System Start. (Robust Version)");
  
  GpsSerial.begin(GPS_BAUD);
  DebugSerial.print("[DEBUG] GPS Serial (Serial1) initialized at ");
  DebugSerial.print(GPS_BAUD);
  DebugSerial.println(" baud.");
  DebugSerial.print("[DEBUG] Calculation formula: h2 = (");
  DebugSerial.print(a, 4);
  DebugSerial.print(" * h1) + ");
  DebugSerial.print(b, 4);
  DebugSerial.println();
  DebugSerial.println("[DEBUG] Waiting for GPS data...");
}

// --- [改进点 2] loop函数结构重构 ---
// loop现在只做两件事: 检查数据接收 和 检查是否有完整句子需要处理
void loop() {
  // 1. 尽可能快地从串口读取数据,这个函数内部是非阻塞的
  readGpsData();

  // 2. 如果已经接收到一条完整的句子 (sentenceReady标志位为true)
  if (sentenceReady) {
    // DebugSerial.print("[DEBUG] Processing sentence: ");
    // DebugSerial.println(nmeaSentence);
    
    // 调用处理函数
    processNmeaSentence(nmeaSentence);
    
    // 清除标志位和缓冲区,为接收下一条做准备
    sentenceReady = false;
    memset(nmeaSentence, 0, NMEA_BUFFER_SIZE); // 清空数组
  }
}

// --- [改进点 3] 新增一个专门的、非阻塞的数据读取函数 ---
void readGpsData() {
  static byte bufferIndex = 0;
  static bool receiving = false;

  while (GpsSerial.available() > 0 && !sentenceReady) {
    char c = GpsSerial.read();

    if (c == '$') {
      // 句子起始符,重置索引并开始记录
      bufferIndex = 0;
      receiving = true;
      nmeaSentence[bufferIndex++] = c;
    } 
    else if (receiving) {
      // 如果正在接收中
      if (c == '\n') {
        // 句子结束符
        nmeaSentence[bufferIndex] = '\0'; // 添加字符串结束符
        receiving = false;
        sentenceReady = true; // 设置标志位,通知loop()可以处理了
        bufferIndex = 0;      // 重置索引
        break; // 已收到完整一句,退出while循环,让loop去处理
      } 
      else if (c != '\r') {
        // 忽略回车符,存储其他字符
        if (bufferIndex < (NMEA_BUFFER_SIZE - 1)) {
          nmeaSentence[bufferIndex++] = c;
        } else {
          // 缓冲区溢出,丢弃这条不完整的数据
          bufferIndex = 0;
          receiving = false;
          DebugSerial.println("[ERROR] NMEA buffer overflow! Discarding sentence.");
        }
      }
    }
  }
}

// --- processNmeaSentence 函数保持不变,它依然是耗时操作的核心 ---
// 但现在它在loop中被安全地调用,不会影响新数据的接收
void processNmeaSentence(const char* sentence) {
  if (strncmp(sentence, "$GPGGA", 6) == 0) {
    char modifiedNmea[250];
    char originalAltitudeStr[15];
    char newAltitudeStr[15];
    
    const char* p_original = sentence;
    char* p_modified = modifiedNmea;
    int commaCount = 0;
    int i = 0;

    // 1. 复制高度字段之前的内容
    while (*p_original != '\0' && *p_original != '*' && commaCount < 9) {
      if (*p_original == ',') {
        commaCount++;
      }
      *p_modified++ = *p_original++;
    }

    // 2. 提取原始高度字符串
    i = 0;
    while (*p_original != '\0' && *p_original != ',') {
      if (i < sizeof(originalAltitudeStr) - 1) {
        originalAltitudeStr[i++] = *p_original;
      }
      p_original++;
    }
    originalAltitudeStr[i] = '\0';

    // 3. 动态计算
    if (strlen(originalAltitudeStr) > 0) {
      float h1 = atof(originalAltitudeStr);
      float h2 = (a * h1) + b;
      dtostrf(h2, 0, 3, newAltitudeStr);
    } else {
      strcpy(newAltitudeStr, ""); // 如果原始高度为空,则新高度也为空
    }
    
    // 4. 拼接新高度
    strcpy(p_modified, newAltitudeStr);
    p_modified += strlen(newAltitudeStr);

    // 5. 复制高度字段之后的内容
    while (*p_original != '\0' && *p_original != '*') {
      *p_modified++ = *p_original++;
    }
    *p_modified = '\0';
    
    // 6. 计算并发送
    byte newChecksum = calculateChecksum(modifiedNmea);
    GpsSerial.print(modifiedNmea);
    GpsSerial.print('*');
    if (newChecksum < 16) GpsSerial.print('0');
    GpsSerial.println(newChecksum, HEX);
    
  } else {
    // 非GPGGA语句,原文转发
    GpsSerial.println(sentence);
  }
}

// 校验和计算函数不变
byte calculateChecksum(const char* sentence) {
  byte checksum = 0;
  for (int i = 1; sentence[i] != '\0' && sentence[i] != '*'; i++) {
    checksum ^= sentence[i];
  }
  return checksum;
}