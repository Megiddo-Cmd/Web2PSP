/* Web2PSP dynamic PSP-button-to-game-action mapper (ES5). */
(function (root) {
  "use strict";
  var api = root.Web2PSP || (root.Web2PSP = {});
  if (api.__inputMapperInstalled) return;
  api.__inputMapperInstalled = true;
  var buttonNames = {
    select: 1, start: 1, up: 1, right: 1, down: 1, left: 1,
    l: 1, r: 1, triangle: 1, circle: 1, cross: 1, square: 1
  };
  function isButton(name) {
    return Object.prototype.hasOwnProperty.call(buttonNames, name);
  }
  var instances = [];
  var bridgeInstalled = false;

  function route(type, event) {
    var list = instances.slice(0);
    for (var i = 0; i < list.length; i++) {
      if (type === "down") list[i]._handleDown(event);
      else list[i]._handleUp(event);
    }
  }

  function installBridge() {
    if (bridgeInstalled || !root.window || typeof root.window.addEventListener !== "function") return;
    root.window.addEventListener("pspbuttondown", function (event) { route("down", event); });
    root.window.addEventListener("pspbuttonup", function (event) { route("up", event); });
    bridgeInstalled = true;
  }

  function InputMapper(initialBindings) {
    if (!(this instanceof InputMapper)) return new InputMapper(initialBindings);
    this._bindings = {};
    this._physical = {};
    this._active = {};
    this._handlers = { down: [], up: [] };
    this._destroyed = false;
    instances.push(this);
    installBridge();
    if (initialBindings) {
      for (var name in buttonNames) {
        if (Object.prototype.hasOwnProperty.call(buttonNames, name) &&
            Object.prototype.hasOwnProperty.call(initialBindings, name)) {
          this.bind(name, initialBindings[name]);
        }
      }
    }
  }

  InputMapper.prototype._emit = function (type, button, action, sourceEvent) {
    var list = this._handlers[type].slice(0);
    var event = {
      type: type,
      button: button,
      action: action,
      buttonMask: sourceEvent && sourceEvent.buttons ? sourceEvent.buttons : 0,
      sourceEvent: sourceEvent || null
    };
    for (var i = 0; i < list.length; i++) list[i](event);
  };

  InputMapper.prototype._release = function (button, sourceEvent) {
    var action = this._active[button];
    if (typeof action === "undefined") return;
    delete this._active[button];
    this._emit("up", button, action, sourceEvent);
  };

  InputMapper.prototype._handleDown = function (event) {
    var button = event && event.buttonName;
    if (this._destroyed || !isButton(button) || this._physical[button]) return;
    this._physical[button] = true;
    if (typeof this._bindings[button] !== "undefined") {
      this._active[button] = this._bindings[button];
      this._emit("down", button, this._active[button], event);
    }
  };

  InputMapper.prototype._handleUp = function (event) {
    var button = event && event.buttonName;
    if (this._destroyed || !isButton(button)) return;
    this._physical[button] = false;
    this._release(button, event);
  };

  InputMapper.prototype.bind = function (button, action) {
    if (this._destroyed) throw new Error("InputMapper has been destroyed");
    button = String(button || "").toLowerCase();
    if (!isButton(button)) throw new Error("Unknown PSP button: " + button);
    if (action === null || action === "") {
      this._release(button, null);
      delete this._bindings[button];
      return this;
    }
    if (typeof action !== "string") throw new TypeError("action must be a string, empty string, or null");
    if (this._active[button] === action) {
      this._bindings[button] = action;
      return this;
    }
    this._release(button, null);
    this._bindings[button] = action;
    if (this._physical[button]) {
      this._active[button] = action;
      this._emit("down", button, action, null);
    }
    return this;
  };

  InputMapper.prototype.unbind = function (button) {
    return this.bind(button, null);
  };

  InputMapper.prototype.convertInput = function (mapping) {
    if (this._destroyed) throw new Error("InputMapper has been destroyed");
    if (!mapping || typeof mapping !== "object") throw new TypeError("mapping must be an object of PSP button names to action names");
    var next = {};
    for (var name in mapping) {
      if (!Object.prototype.hasOwnProperty.call(mapping, name)) continue;
      var button = String(name).toLowerCase();
      var action = mapping[name];
      if (!isButton(button)) throw new Error("Unknown PSP button: " + button);
      if (action === null || action === "") continue;
      if (typeof action !== "string") throw new TypeError("action must be a string, empty string, or null");
      next[button] = action;
    }
    for (var buttonName in buttonNames) {
      if (!Object.prototype.hasOwnProperty.call(buttonNames, buttonName)) continue;
      if (Object.prototype.hasOwnProperty.call(next, buttonName)) this.bind(buttonName, next[buttonName]);
      else this.unbind(buttonName);
    }
    return this;
  };

  InputMapper.prototype.on = function (type, callback) {
    if (type !== "down" && type !== "up") throw new Error("event type must be 'down' or 'up'");
    if (typeof callback !== "function") throw new TypeError("callback must be a function");
    this._handlers[type].push(callback);
    return this;
  };

  InputMapper.prototype.off = function (type, callback) {
    if (type !== "down" && type !== "up") return this;
    var list = this._handlers[type];
    for (var i = list.length - 1; i >= 0; i--) {
      if (list[i] === callback) list.splice(i, 1);
    }
    return this;
  };

  InputMapper.prototype.isDown = function (action) {
    for (var button in this._active) {
      if (Object.prototype.hasOwnProperty.call(this._active, button) && this._active[button] === action) return true;
    }
    return false;
  };

  InputMapper.prototype.destroy = function () {
    if (this._destroyed) return;
    for (var button in this._active) {
      if (Object.prototype.hasOwnProperty.call(this._active, button)) this._release(button, null);
    }
    this._destroyed = true;
    for (var i = instances.length - 1; i >= 0; i--) {
      if (instances[i] === this) instances.splice(i, 1);
    }
    this._handlers.down.length = 0;
    this._handlers.up.length = 0;
  };

  api.InputMapper = InputMapper;
  api.createInputMapper = function (bindings) { return new InputMapper(bindings); };
  api.convertInput = function (mapper, mapping) {
    if (!(mapper instanceof InputMapper)) throw new TypeError("first argument must be an InputMapper");
    return mapper.convertInput(mapping);
  };

  function objIndex(value, length) {
    var n = parseInt(value, 10);
    if (!n || !isFinite(n)) throw new Error("OBJ index must be a non-zero integer");
    n = n > 0 ? n - 1 : length + n;
    if (n < 0 || n >= length) throw new Error("OBJ index is outside its source array");
    return n;
  }

  api.parseOBJ = function (source, options) {
    var positions = [], texcoords = [], sourceNormals = [];
    var vertices = [], uvs = [], normals = [], indices = [], lookup = {};
    var lines = String(source || "").split(/\r?\n/);
    function resolveVertex(token) {
      var parts = token.split("/"), pi = objIndex(parts[0], positions.length);
      var ti = parts.length > 1 && parts[1] ? objIndex(parts[1], texcoords.length) : -1;
      var ni = parts.length > 2 && parts[2] ? objIndex(parts[2], sourceNormals.length) : -1;
      var key = pi + "/" + ti + "/" + ni, index = lookup[key];
      if (typeof index !== "number") {
        if (vertices.length / 3 >= 128) throw new Error("OBJ exceeds the 128-vertex runtime limit");
        index = vertices.length / 3;
        lookup[key] = index;
        vertices.push(positions[pi][0], positions[pi][1], positions[pi][2]);
        uvs.push(ti >= 0 ? texcoords[ti][0] : 0, ti >= 0 ? texcoords[ti][1] : 0);
        normals.push(ni >= 0 ? sourceNormals[ni][0] : 0,
                     ni >= 0 ? sourceNormals[ni][1] : 0,
                     ni >= 0 ? sourceNormals[ni][2] : 0);
      }
      return index;
    }
    for (var lineNo = 0; lineNo < lines.length; lineNo++) {
      var line = lines[lineNo].replace(/#.*/, "").replace(/^\s+|\s+$/g, "");
      if (!line) continue;
      var fields = line.split(/\s+/), values = [];
      if (fields[0] === "v" || fields[0] === "vt" || fields[0] === "vn") {
        for (var f = 1; f < fields.length; f++) {
          var n = Number(fields[f]);
          if (!isFinite(n)) throw new Error("Invalid OBJ number at line " + (lineNo + 1));
          values.push(n);
        }
        if (fields[0] === "v" && values.length >= 3) positions.push(values);
        else if (fields[0] === "vt" && values.length >= 2) texcoords.push(values);
        else if (fields[0] === "vn" && values.length >= 3) sourceNormals.push(values);
      } else if (fields[0] === "f") {
        if (fields.length < 4) throw new Error("OBJ face requires at least 3 vertices");
        var face = [];
        for (var v = 1; v < fields.length; v++) face.push(resolveVertex(fields[v]));
        for (var t = 1; t + 1 < face.length; t++) {
          if (indices.length >= 384) throw new Error("OBJ exceeds the 384-index runtime limit");
          indices.push(face[0], face[t], face[t + 1]);
        }
      }
    }
    if (!vertices.length || !indices.length) throw new Error("OBJ has no supported triangle faces");
    var mesh = { vertices: vertices, uvs: uvs, normals: normals, indices: indices };
    if (options && options.material) mesh.material = options.material;
    return mesh;
  };

  api.loadOBJ = function (path, options) {
    if (typeof api.readText !== "function") throw new Error("Web2PSP.readText is unavailable");
    return api.parseOBJ(api.readText(path), options);
  };

  api.createKeyframeAnimation = function (keyframes, options) {
    if (!keyframes || !keyframes.length) throw new Error("keyframes must be a non-empty array");
    options = options || {};
    var frames = keyframes.slice(0).sort(function (a, b) { return a.time - b.time; });
    for (var i = 0; i < frames.length; i++) {
      if (!isFinite(frames[i].time) || frames[i].time < 0 ||
          (i && frames[i].time <= frames[i - 1].time)) throw new Error("keyframe times must be unique increasing non-negative numbers");
    }
    var lastTime = frames[frames.length - 1].time;
    var duration = options.duration === undefined ? lastTime : Number(options.duration);
    if (!(duration > 0)) duration = 1;
    if (!isFinite(duration) || duration < lastTime) throw new Error("animation duration must cover all keyframes");
    var loop = options.loop !== false;
    function vector(frame, key, fallback) { return frame[key] || fallback; }
    function sample(time) {
      time = Number(time);
      if (!isFinite(time)) throw new Error("animation time must be finite");
      if (loop) time = ((time % duration) + duration) % duration;
      else if (time < 0) time = 0;
      else if (time > duration) time = duration;
      var left = frames[0], right = frames[frames.length - 1];
      if (time <= frames[0].time) right = left;
      else if (time >= lastTime) left = right;
      else {
      for (var j = 0; j + 1 < frames.length; j++) {
        if (time >= frames[j].time && time <= frames[j + 1].time) {
          left = frames[j]; right = frames[j + 1]; break;
        }
      }
      }
      var span = right.time - left.time;
      var t = span > 0 ? (time - left.time) / span : 0;
      function blend(key, fallback) {
        var a = vector(left, key, fallback), b = vector(right, key, a), out = [];
        for (var k = 0; k < 3; k++) out[k] = Number(a[k]) + (Number(b[k]) - Number(a[k])) * t;
        return out;
      }
      return { position: blend("position", [0, 0, 0]),
               rotation: blend("rotation", [0, 0, 0]),
               scale: blend("scale", [1, 1, 1]) };
    }
    return { duration: duration, loop: loop, sample: sample };
  };
}(this));
