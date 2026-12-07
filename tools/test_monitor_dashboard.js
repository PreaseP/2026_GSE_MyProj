"use strict";
const assert = require("node:assert/strict");
const {validateSnapshot, summarize, sampleSnapshot, cityClockLabel} = require("../monitoring/dashboard.js");
const data = validateSnapshot(sampleSnapshot());
const totals = summarize(data);
assert.equal(data.houses.length,280);
assert.equal(data.houses.filter(h=>h.owner_id!==null).length,210);
assert.equal(totals.npcs.filter(e=>e.job==="courier").length,14);
assert.equal(new Set(totals.npcs.map(e=>e.house_id)).size,210);
assert(totals.npcs.every(e=>e.known_towns.length===1));
assert.equal(totals.npcs.length,210);
assert.equal(totals.monsters.length,70);
assert.equal(totals.towns.length,7);
assert.equal(new Set(totals.npcs.map(e=>e.name)).size,210);
assert.equal(totals.npcs[0].name,"Ethan Carter");
assert(totals.towns.every(t=>t.residents.length===30));
assert.equal(totals.towns.reduce((n,t)=>n+t.residentWealth,0),totals.wealth);
const bad=structuredClone(data);
bad.entities.push({...bad.entities[0]});
assert.throws(()=>validateSnapshot(bad),/ID/);
const dead=structuredClone(data);
dead.entities[1].alive=false;
dead.entities[1].health=0;
assert.equal(summarize(validateSnapshot(dead)).npcs.length,210);
assert.equal(summarize(dead).npcs.filter(e=>e.alive).length,209);
const ending = structuredClone(dead);
Object.assign(ending.world, {
  ending_complete: true,
  city_minute: 480,
  player_stage: "prototype.city_hospital",
});
ending.entities.push({...ending.entities[1], id: "282", name: "Maya Whitmore", alive: true, health: 70,
  external_arrival: true, home_town: 2, current_town: 2, house_id: -1});
const epilogue = summarize(validateSnapshot(ending));
const lost = ending.entities[1];
assert.equal(epilogue.npcs.length,211);
assert.equal(epilogue.living.length,210);
assert.equal(epilogue.arrivals.length,1);
assert(!epilogue.towns[lost.home_town].residents.some(e=>e.id===lost.id));
assert(epilogue.towns.every(t=>t.present.every(e=>e.alive)));
assert.equal(epilogue.towns[0].healthPercent,100);
assert.equal(epilogue.towns[2].healthPercent,99);
assert.equal(cityClockLabel(480),"도시 시각 08:00 · 낮");
assert.equal(cityClockLabel(1200),"도시 시각 20:00 · 밤");
assert.equal(cityClockLabel(undefined),"");
for (const fields of [{ending_complete:1}, {city_minute:1440}, {player_stage:" "}]) {
  assert.throws(()=>validateSnapshot({...ending,world:{...ending.world,...fields}}));
}
const malformed=structuredClone(data);
malformed.entities[0].weights.greed=Infinity;
assert.throws(()=>validateSnapshot(malformed));
const unnamed=structuredClone(data);
unnamed.entities[1].name="   ";
assert.throws(()=>validateSnapshot(unnamed),/이름/);
const legacy=structuredClone(data);
legacy.entities.forEach(e=>delete e.name);
assert.equal(summarize(validateSnapshot(legacy)).npcs.length,210);
const duplicateHome=structuredClone(data);
duplicateHome.houses[1].owner_id=duplicateHome.houses[0].owner_id;
assert.throws(()=>validateSnapshot(duplicateHome),/주택/);
const future=structuredClone(data);
future.towns[0].known_reports[0].observed_at=10;
assert.throws(()=>validateSnapshot(future),/미래/);
const oldFormat=structuredClone(data);
delete oldFormat.houses;delete oldFormat.letters;
oldFormat.entities.forEach(e=>{delete e.house_id;delete e.mail_id;delete e.migration_target;delete e.known_towns;});
oldFormat.towns.forEach(t=>{delete t.known_reports;delete t.half_extent;delete t.housing_capacity;});
validateSnapshot(oldFormat);
console.log("Dashboard schema, housing, news, population and town aggregation checks passed.");
