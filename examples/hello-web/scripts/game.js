// Runs at startup in Duktape. This demonstrates the deliberately small browser facade.
var greeting = Web2PSP.readText("assets/greeting.txt");
console.log(greeting, "bytes:", Web2PSP.assetSize("assets/greeting.txt"));

var inputMapper = Web2PSP.createInputMapper({ cross: "jump", circle: "cancel" });
var inputModes = {
  selection: { cross: "select", circle: "back", up: "previous", down: "next" },
  play: { cross: "jump", circle: "attack", left: "moveLeft", right: "moveRight" }
};
function setInputScene(sceneName) {
  var mapping = inputModes[sceneName];
  if (!mapping) throw new Error("Unknown input scene: " + sceneName);
  Web2PSP.convertInput(inputMapper, mapping);
}
setInputScene("selection"); // call setInputScene("play") when gameplay starts
inputMapper.on("down", function (event) {
  console.log("PSP action down:", event.action, "button:", event.button);
});
inputMapper.on("up", function (event) {
  console.log("PSP action up:", event.action, "button:", event.button);
});

var gameCanvas = document.getElementById("game");
var gameContext = gameCanvas && gameCanvas.getContext("2d");
var playerX = 20;
var pulse = 0;
if (gameContext) {
  gameContext.fillStyle = "#174a7e";
  gameContext.fillRect(8, 222, 464, 42);
  gameContext.strokeStyle = "#ffffff";
  gameContext.strokeRect(8, 222, 464, 42);
  gameContext.drawImage(Web2PSP.loadBMP("assets/icon.bmp"), 440, 234);
  gameContext.fillStyle = "#f4c542";
  gameContext.fillRect(playerX, 234, 18, 18);
}

window.addEventListener("keydown", function (event) {
  if (!gameContext) return;
  if (event.key === "ArrowLeft") playerX -= 8;
  if (event.key === "ArrowRight") playerX += 8;
  if (playerX < 16) playerX = 16;
  if (playerX > 424) playerX = 424;
  gameContext.clearRect(12, 226, 420, 34);
  gameContext.fillStyle = "#f4c542";
  gameContext.fillRect(playerX, 234, 18, 18);
});

setInterval(function () {
  if (!gameContext) return;
  pulse = (pulse + 1) % 2;
  gameContext.fillStyle = pulse ? "#61c0bf" : "#42a5a0";
  gameContext.fillRect(390, 238, 12, 12);
}, 500);
