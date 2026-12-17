import { setUpJaw, sendJaw, jawWait, jawVar, jaw } from "JawHelper";
console.log("js flow", 1 + 1);
const hp = jawVar("hp"), pos = jawVar("pos");
pos[1] = 7;
for (let i = 0; i < 3; i++) { hp[0] -= 10; jawWait(5); }
jaw.jawbreaker.print("cmd from js");
console.log("tok", jaw.call("jawbreaker.randomToken", 4).length);
setUpJaw("side.jb");
sendJaw("end.py");
console.log("never");
