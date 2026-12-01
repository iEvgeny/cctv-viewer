// Helpers
function parseOptions(str) {
    var obj = {};
    var regexp = /-([a-z0-9_:]+)\s([a-z0-9_.,:]+)/g;
    var pairs = str.match(regexp);

    if (Array.isArray(pairs)) {
        for (var i = 0; i < pairs.length; ++i) {
            var arr = pairs[i].split(/\s/);
            obj[arr[0].slice(1)] = arr[1];
        }
    }

    return obj;
}

function stringifyOptions(obj) {
    var str = "";

    for (var key in obj) {
        if (typeof obj[key] === "string" || typeof obj[key] === "number") {
            str += "-%1 %2 ".arg(key).arg(obj[key]);
        }
    }

    return str.trim();
}

// Typography
var THIN_SPACE = "\u2009";

// Objects
// NOTE: Shallow, not recursive "cloning"!
Object.defineProperty(Object, "assignDefault", {
                          enumerable: false,
                          configurable: true,
                          writable: true,
                          value: function(target) {
                              if (!(target instanceof Object)) {
                                  throw new TypeError("Cannot convert first argument to object");
                              }

                              for (var i = 1; i < arguments.length; ++i) {
                                  var source = arguments[i];

                                  if (!(source instanceof Object)) {
                                      continue;
                                  }

                                  for (var key in source) {
                                      if (target[key] === undefined) {
                                        target[key] = source[key];
                                      }
                                  }
                              }

                              return target;
                          }
                      });

// Strings
String.prototype.isEmpty = function() {
    return this.length === 0 || !this.trim();
};

String.prototype.leadingChars = function(fieldWidth, fillChar) {
    var chars = "";

    if (fillChar === undefined) {
        fillChar = " ";
    }

    for (var i = 0; i < fieldWidth - this.length; ++i) {
        chars += fillChar;
    }

    return chars + this;
}

// Math
function isNumeric(n) {
  return !isNaN(parseFloat(n)) && isFinite(n);
}

Number.prototype.clamp = function(min, max) {
    return Math.min(Math.max(this, min), max);
}

Number.prototype.inRange = function(min, max) {
    return this >= min && this <= max;
}

// Other
//function sleep(ms) {
//  return new Promise(resolve => setTimeout(resolve, ms));
//}

// Debug
function log_info(message) {
    console.log(message);
}

function log_error(message) {
    console.log("ERROR: " + message);
}
