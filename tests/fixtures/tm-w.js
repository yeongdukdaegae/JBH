import { transmittToOther, isTransmitted, transmittContent } from "JawHelper";
console.log("JS 받음: " + isTransmitted("toJs") + " " + transmittContent("toJs") + " " + isTransmitted("toJs"));
transmittToOther("fromJs", "JS→JB");
