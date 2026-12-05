/* Web2PSP dynamic PSP-button-to-game-action mapper (ES5). */
(function (root) {
  "use strict";
  var api = root.Web2PSP || (root.Web2PSP = {});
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
}(this));
