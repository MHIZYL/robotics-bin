#include <Arduino.h>
#include "esp_camera.h"
#include <WiFi.h>
#include <WebServer.h>
#include "config.h"
#include "web_index.h"

// Function Declarations
void setupCamera();
void setupWiFi();
void setupWebServer();
void sendDataToMega();
void processFrame(camera_fb_t * fb);
void drawObjects(camera_fb_t * fb);
bool isTargetColor(uint8_t r, uint8_t g, uint8_t b); // Function Prototype

WebServer server(80);

// Global State
bool ballDetected = false;
int ballX = 0;
int ballY = 0;
uint32_t lastPixelCount = 0;
int numObjects = 0;

struct DetectedObject {
  int x, y, pixels;
  String label;
  String distance_str;
  int min_gx, max_gx, min_gy, max_gy;
};
DetectedObject objects[10]; 

// Detection Config
#define GRID_W 16
#define GRID_H 12
#define BLOCK_SIZE 20
#define SUBSAMPLE 2 

void setup() {
  Serial.begin(115200);
  Serial.println("Starting ESP32-CAM Green Tracker...");

  setupCamera();
  setupWiFi();
  setupWebServer();
}

void loop() {
  server.handleClient();
  
  camera_fb_t *fb = esp_camera_fb_get();
  if (fb) {
      processFrame(fb);
      sendDataToMega();
      esp_camera_fb_return(fb);
  }
  
  delay(10);
}

// --- UPDATED COLOR DETECTION (GREEN) ---
bool isTargetColor(uint8_t r, uint8_t g, uint8_t b) {
  // Green Detection Logic:
  // 1. Green must be dominant (G > R and G > B)
  // 2. Green must be significant (> 60)
  
  return (g > 70) && (g > r + 20) && (g > b + 10);
}
// ----------------------------------------

void processFrame(camera_fb_t * fb) {
    uint8_t grid[GRID_H][GRID_W] = {0}; 
    
    // 1. Fill Grid
    for (int y = 0; y < fb->height; y += SUBSAMPLE) {
      for (int x = 0; x < fb->width; x += SUBSAMPLE) {
        int index = (y * fb->width + x) * 2;
        if (index + 1 >= fb->len) continue;
        
        uint8_t r = (fb->buf[index] & 0xF8);
        uint8_t g = ((fb->buf[index] & 0x07) << 5) | ((fb->buf[index+1] & 0xE0) >> 3);
        uint8_t b = (fb->buf[index+1] & 0x1F) << 3;

        if (isTargetColor(r, g, b)) {
           int gx = x / BLOCK_SIZE;
           int gy = y / BLOCK_SIZE;
           if (gx < GRID_W && gy < GRID_H) {
             if (grid[gy][gx] < 255) grid[gy][gx]++;
           }
        }
      }
    }

    // 2. Cluster
    bool visited[GRID_H][GRID_W] = {false};
    numObjects = 0; 

    for (int gy = 0; gy < GRID_H; gy++) {
      for (int gx = 0; gx < GRID_W; gx++) {
        if (grid[gy][gx] > 0 && !visited[gy][gx]) {
           // BFS 
           int qx[GRID_W * GRID_H];
           int qy[GRID_W * GRID_H];
           int head = 0, tail = 0;
           
           qx[tail] = gx; qy[tail] = gy; tail++;
           visited[gy][gx] = true;
           
           int min_gx = gx, max_gx = gx;
           int min_gy = gy, max_gy = gy;
           int totalClusterPixels = 0;
           
           while(head < tail) {
             int cx = qx[head];
             int cy = qy[head];
             head++;
             
             totalClusterPixels += grid[cy][cx];
             
             if (cx < min_gx) min_gx = cx;
             if (cx > max_gx) max_gx = cx;
             if (cy < min_gy) min_gy = cy;
             if (cy > max_gy) max_gy = cy;
             
             int dx[] = {-1, 1, 0, 0};
             int dy[] = {0, 0, -1, 1};
             
             for (int i=0; i<4; i++) {
               int nx = cx + dx[i];
               int ny = cy + dy[i];
               
               if (nx >=0 && nx < GRID_W && ny >= 0 && ny < GRID_H) {
                 if (grid[ny][nx] > 0 && !visited[ny][nx]) {
                   visited[ny][nx] = true;
                   qx[tail] = nx; qy[tail] = ny; tail++;
                 }
               }
             }
           }
           
           if (totalClusterPixels > 4) { 
              if (numObjects < 10) {
                  int cX = ((min_gx + max_gx) * BLOCK_SIZE) / 2 + (BLOCK_SIZE/2);
                  int cY = ((min_gy + max_gy) * BLOCK_SIZE) / 2 + (BLOCK_SIZE/2);
                  
                  int realPixels = totalClusterPixels * (SUBSAMPLE * SUBSAMPLE);
                  
                  objects[numObjects] = {cX, cY, realPixels, "Obj", "", min_gx, max_gx, min_gy, max_gy};
                  
                  float dist_cm = 1200.0 / sqrt((float)realPixels / 16.0); 
                  if (dist_cm < 5) dist_cm = 5; 
                  if (dist_cm > 200) dist_cm = 200; 
                  objects[numObjects].distance_str = String((int)dist_cm) + " cm";
                  objects[numObjects].label = "Target";
                  
                  numObjects++;
              }
           }
        }
      }
    }

    // 3. Sort (Largest First)
    for (int i = 0; i < numObjects - 1; i++) {
        for (int j = 0; j < numObjects - i - 1; j++) {
            if (objects[j].pixels < objects[j + 1].pixels) {
                DetectedObject temp = objects[j];
                objects[j] = objects[j + 1];
                objects[j + 1] = temp;
            }
        }
    }
    
    // Update Global Targeting
    if (numObjects > 0) {
        ballDetected = true;
        ballX = objects[0].x;
        ballY = objects[0].y;
        lastPixelCount = objects[0].pixels;
    } else {
        ballDetected = false;
        lastPixelCount = 0;
    }
}

void sendDataToMega() {
  static unsigned long lastSendTime = 0;
  if (millis() - lastSendTime > 100) { 
      lastSendTime = millis();
      
      String data = "<";
      if (ballDetected) {
         int dist = 0;
         if (objects[0].distance_str.length() > 0) {
             dist = objects[0].distance_str.toInt(); 
         }
         
         data += "1,";
         data += String(ballX) + ",";
         data += String(ballY) + ",";
         data += String(dist);
      } else {
         data += "0,0,0,0";
      }
      data += ">";
      
      Serial.println(data);
  }
}

// ... Drawing Helpers and Setup (Kept similar for brevity) 

const uint8_t font5x7[][5] = {
  {0x3E, 0x51, 0x49, 0x45, 0x3E}, // 0
  {0x00, 0x42, 0x7F, 0x40, 0x00}, // 1
  {0x42, 0x61, 0x51, 0x49, 0x46}, // 2
  {0x21, 0x41, 0x45, 0x4B, 0x31}, // 3
  {0x18, 0x14, 0x12, 0x7F, 0x10}, // 4
  {0x27, 0x45, 0x45, 0x45, 0x39}, // 5
  {0x3C, 0x4A, 0x49, 0x49, 0x30}, // 6
  {0x01, 0x71, 0x09, 0x05, 0x03}, // 7
  {0x36, 0x49, 0x49, 0x49, 0x36}, // 8
  {0x06, 0x49, 0x49, 0x29, 0x1E}, // 9
  {0x00, 0x00, 0x00, 0x00, 0x00}, // Space (10)
  {0x00, 0x36, 0x36, 0x00, 0x00}, // : (11)
  {0x63, 0x14, 0x08, 0x14, 0x63}, // X (12)
  {0x07, 0x08, 0x70, 0x08, 0x07}, // Y (13)
};

int getFontIndex(char c) {
  if (c >= '0' && c <= '9') return c - '0';
  if (c == ' ') return 10;
  if (c == ':') return 11;
  if (c == 'X') return 12;
  if (c == 'Y') return 13;
  return 10;
}

void drawChar(camera_fb_t *fb, int x, int y, char c, uint16_t color) {
  int idx = getFontIndex(c);
  for (int i = 0; i < 5; i++) {
    uint8_t line = font5x7[idx][i];
    for (int j = 0; j < 7; j++) {
      if (line & (1 << j)) {
        int px = x + i;
        int py = y + j;
        if (px >= 0 && px < fb->width && py >= 0 && py < fb->height) {
             int index = (py * fb->width + px) * 2;
             fb->buf[index] = (color >> 8) & 0xFF;
             fb->buf[index+1] = color & 0xFF; 
        }
      }
    }
  }
}

void drawString(camera_fb_t *fb, int x, int y, String str, uint16_t color) {
  for (int i = 0; i < str.length(); i++) {
    drawChar(fb, x + (i * 6), y, str[i], color);
  }
}

void drawObjects(camera_fb_t *fb) {
    for (int i = 0; i < numObjects; i++) {
        int px_min_x = objects[i].min_gx * BLOCK_SIZE;
        int px_max_x = (objects[i].max_gx + 1) * BLOCK_SIZE - 1;
        int px_min_y = objects[i].min_gy * BLOCK_SIZE;
        int px_max_y = (objects[i].max_gy + 1) * BLOCK_SIZE - 1;
        
        if (px_max_x >= fb->width) px_max_x = fb->width - 1;
        if (px_max_y >= fb->height) px_max_y = fb->height - 1;

        // Draw Box Lines (GREEN for Green Detection)
        uint16_t boxColor = 0x07E0; // Green565

        for (int x = px_min_x; x <= px_max_x; x++) {
             int idx1 = (px_min_y * fb->width + x) * 2;
             fb->buf[idx1] = (boxColor >> 8); fb->buf[idx1+1] = (boxColor & 0xFF);
             int idx2 = (px_max_y * fb->width + x) * 2;
             fb->buf[idx2] = (boxColor >> 8); fb->buf[idx2+1] = (boxColor & 0xFF);
        }
        for (int y = px_min_y; y <= px_max_y; y++) {
             int idx1 = (y * fb->width + px_min_x) * 2;
             fb->buf[idx1] = (boxColor >> 8); fb->buf[idx1+1] = (boxColor & 0xFF);
             int idx2 = (y * fb->width + px_max_x) * 2;
             fb->buf[idx2] = (boxColor >> 8); fb->buf[idx2+1] = (boxColor & 0xFF);
        }
        
        String textStr = objects[i].label; // + "(" + objects[i].distance_str + ")";
        int tx = px_min_x;
        int ty = px_min_y - 10;
        if (ty < 0) ty = px_max_y + 5; 
        
        if (tx < fb->width - 10 && ty < fb->height - 10) {
            drawString(fb, tx, ty, textStr, boxColor); 
        }
    }
}

void handleStream() {
  WiFiClient client = server.client();
  String response = "HTTP/1.1 200 OK\r\n";
  response += "Content-Type: multipart/x-mixed-replace; boundary=frame\r\n\r\n";
  server.sendContent(response);

  while (client.connected()) {
    camera_fb_t *fb = esp_camera_fb_get();
    if (!fb) {
      Serial.println("Camera capture failed");
      break;
    }

    processFrame(fb);
    drawObjects(fb);
    sendDataToMega(); 

    uint8_t *jpg_buf = NULL;
    size_t jpg_len = 0;
    bool jpeg_converted = fmt2jpg(fb->buf, fb->len, fb->width, fb->height, PIXFORMAT_RGB565, 30, &jpg_buf, &jpg_len);
    esp_camera_fb_return(fb); 

    if (!jpeg_converted) {
      Serial.println("JPEG compression failed");
      break;
    }
    response = "--frame\r\n";
    response += "Content-Type: image/jpeg\r\n\r\n";
    server.sendContent(response);
    client.write(jpg_buf, jpg_len);
    server.sendContent("\r\n");
    free(jpg_buf); 
  }
}

void setupCamera() {
  camera_config_t config;
  config.ledc_channel = LEDC_CHANNEL_0;
  config.ledc_timer = LEDC_TIMER_0;
  config.pin_d0 = Y2_GPIO_NUM;
  config.pin_d1 = Y3_GPIO_NUM;
  config.pin_d2 = Y4_GPIO_NUM;
  config.pin_d3 = Y5_GPIO_NUM;
  config.pin_d4 = Y6_GPIO_NUM;
  config.pin_d5 = Y7_GPIO_NUM;
  config.pin_d6 = Y8_GPIO_NUM;
  config.pin_d7 = Y9_GPIO_NUM;
  config.pin_xclk = XCLK_GPIO_NUM;
  config.pin_pclk = PCLK_GPIO_NUM;
  config.pin_vsync = VSYNC_GPIO_NUM;
  config.pin_href = HREF_GPIO_NUM;
  config.pin_sccb_sda = SIOD_GPIO_NUM; 
  config.pin_sccb_scl = SIOC_GPIO_NUM; 
  config.pin_pwdn = PWDN_GPIO_NUM;
  config.pin_reset = RESET_GPIO_NUM;
  config.xclk_freq_hz = 20000000;
  config.pixel_format = PIXFORMAT_RGB565; 
  config.frame_size = FRAMESIZE_QVGA;     
  config.jpeg_quality = 30;               
  config.fb_count = 2;                    

  esp_err_t err = esp_camera_init(&config);
  if (err != ESP_OK) {
    Serial.printf("Camera init failed with error 0x%x", err);
    return;
  }
  Serial.println("Camera initialized successfully");
}

void setupWiFi() {
  WiFi.mode(WIFI_AP); 
  bool result = WiFi.softAP(WIFI_SSID, WIFI_PASS, 1, 0, 4); 

  if (result) {
    Serial.println("WiFi AP Started successfully!");
    IPAddress IP = WiFi.softAPIP();
    Serial.print("AP IP address: ");
    Serial.println(IP);
  } else {
    Serial.println("WiFi AP Failed to start!");
  }
}

void setupWebServer() {
  server.on("/", HTTP_GET, []() {
    server.send(200, "text/html", index_html);
  });
  server.on("/status", HTTP_GET, []() {
    String json = "{";
    json += "\"detected\":";
    json += ballDetected ? "true" : "false";
    json += "}";
    server.send(200, "application/json", json);
  });
  server.on("/stream", HTTP_GET, handleStream);
  server.begin();
  Serial.println("Web Server started!");
}
