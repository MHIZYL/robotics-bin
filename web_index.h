#ifndef WEB_INDEX_H
#define WEB_INDEX_H

const char index_html[] PROGMEM = R"rawliteral(
<!DOCTYPE html>
<html>
<head>
  <meta name="viewport" content="width=device-width, initial-scale=1">
  <style>
    body { font-family: Arial; text-align: center; margin:0px auto; padding-top: 30px; background-color: #222; color: #fff; }
    h1 { color: #f39c12; }
    img { width: auto ; max-width: 100% ; height: auto ; }
    .button { background-color: #e74c3c; border: none; color: white; padding: 10px 20px; text-align: center; text-decoration: none; display: inline-block; font-size: 16px; margin: 4px 2px; cursor: pointer; border-radius: 5px; }
    .data-box { background-color: #333; padding: 15px; border-radius: 10px; margin: 20px auto; width: 80%; max-width: 400px; text-align: left; }
    .data-item { margin: 5px 0; font-size: 18px; }
    .label { font-weight: bold; color: #3498db; }
  </style>
</head>
<body>
  <h1>ESP32-CAM Robot Vision</h1>
  
  <div>
    <img src="/stream" id="stream-container" alt="Camera Stream">
  </div>

  <div class="data-box">
    <h3>Detection Status</h3>
    <div class="data-item"><span class="label">Detected:</span> <span id="detected-status">Scanning...</span></div>
    <div class="data-item"><span class="label">Objects:</span> <span id="object-count">0</span></div>
    <div class="data-item"><span class="label">Closest:</span> <span id="closest-dist">-</span></div>
    <div id="objects-list" style="font-size: 14px; margin-top: 10px; color: #aaa;"></div>
  </div>

  <script>
    setInterval(function() {
      fetch('/status')
        .then(response => response.json())
        .then(data => {
          document.getElementById('detected-status').innerText = data.detected ? "YES" : "NO";
          document.getElementById('detected-status').style.color = data.detected ? "#2ecc71" : "#e74c3c";
          document.getElementById('object-count').innerText = data.object_count;
          
          let listHtml = "";
          if (data.objects && data.objects.length > 0) {
             // Find closest (largest pixel count)
             let maxPixels = 0;
             let closestDist = "-";
             
             data.objects.forEach(obj => {
                listHtml += `<div>${obj.label}: ${obj.distance_str} (${obj.pixels}px)</div>`;
                if (obj.pixels > maxPixels) {
                   maxPixels = obj.pixels;
                   closestDist = obj.distance_str;
                }
             });
             document.getElementById('closest-dist').innerText = closestDist;
          } else {
             document.getElementById('closest-dist').innerText = "-";
          }
          document.getElementById('objects-list').innerHTML = listHtml;
        });
    }, 500); // Update status every 500ms
  </script>
</body>
</html>
)rawliteral";

#endif
