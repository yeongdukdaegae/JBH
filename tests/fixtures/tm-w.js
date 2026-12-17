import { transmittToOther, isTransmitted, transmittContent, transmittType } from "JawHelper";
console.log("JS 받음: " + isTransmitted("toJs") + " " + transmittType("toJs") + " " + transmittContent("toJs") + " " + isTransmitted("toJs"));
transmittToOther("fromJs", true, "bit");
try { transmittContent("toJs", "int"); } catch (e) { console.log("JS 형식 오류: " + String(e.message).includes("string 로 왔습니다")); }
