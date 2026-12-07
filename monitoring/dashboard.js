"use strict";

const JOBS = {hunter:"사냥꾼",merchant:"상인",raider:"약탈자",seeker:"구도자",monster:"고장 드론",player:"현장 요원",courier:"전령"};
const ACTIVITIES = {travel:"이동",hunt:"사냥",raid:"약탈",trade:"거래",rest:"귀환·회복",reflect:"성찰",dead:"사망",home:"귀가·거주",deliver:"편지 배달",return_home:"우체국 귀환",migrate:"이사"};
const COLORS = {hunter:"#76dca8",merchant:"#edcd75",raider:"#ee7f8e",seeker:"#a894ed",monster:"#f9a265",player:"#63dddf",courier:"#79cbff"};
const INDOOR_STAGES = {
  "prototype.repair_workshop": "정비소",
  "prototype.inspection_area": "폐쇄된 점검 구역",
  "prototype.service_passage": "정비 통로",
  "prototype.central_facility": "중앙 시설",
  "prototype.city_hospital": "병원",
};

function cityClockLabel(minute) {
  if (minute === undefined) return "";
  const period = minute < 300 || minute >= 1200 ? "밤" : minute < 480 ? "새벽" : minute < 1020 ? "낮" : "저녁";
  const hours = String(Math.floor(minute / 60)).padStart(2, "0");
  const minutes = String(minute % 60).padStart(2, "0");
  return `도시 시각 ${hours}:${minutes} · ${period}`;
}

function validateSnapshot(value) {
  const fail = message => {throw new Error(message);};
  const num = (v, name, min = -Infinity, integer = false) => {
    if (typeof v !== "number" || !Number.isFinite(v) || v < min || (integer && !Number.isSafeInteger(v))) fail(`${name}: 유효한 숫자가 필요합니다.`);
  };
  const pos = p => {if(!p || typeof p !== "object") fail("위치 x/y가 필요합니다."); num(p.x,"position.x"); num(p.y,"position.y");};
  if (!value || value.type !== "world_snapshot" || value.schema_version !== 1) fail("world_snapshot / schema_version 1 메시지가 필요합니다.");
  if(typeof value.session_id !== "string" || !value.session_id.length || value.session_id.length > 128) fail("session_id가 필요합니다.");
  num(value.sequence,"sequence",0,true); num(value.sent_at_ms,"sent_at_ms",0);
  const world = value.world;
  if(!world || typeof world.seed !== "string" || typeof world.paused !== "boolean" || typeof world.pk !== "boolean") fail("world seed/paused/pk가 필요합니다.");
  num(world.time_seconds,"time_seconds",0); num(world.trades,"trades",0,true); num(world.respawns,"respawns",0,true);
  if (world.ending_complete !== undefined && typeof world.ending_complete !== "boolean") fail("ending_complete: boolean이 필요합니다.");
  if (world.city_minute !== undefined) {
    num(world.city_minute,"city_minute",0,true);
    if (world.city_minute >= 1440) fail("city_minute: 0~1439가 필요합니다.");
  }
  if (world.player_stage !== undefined && (typeof world.player_stage !== "string" || !world.player_stage.trim() ||
      world.player_stage.length > 80)) fail("player_stage: 1~80자 문자열이 필요합니다.");
  if(!Array.isArray(value.towns) || !value.towns.length || value.towns.length > 100 || !Array.isArray(value.entities) || value.entities.length > 10000) fail("towns와 entities 배열이 필요합니다.");
  const towns = new Set();
  for (const town of value.towns) {
    if(!town) fail("마을 객체가 필요합니다."); num(town.id,"town.id",0,true);
    if(towns.has(town.id) || typeof town.name !== "string" || !town.name.length || town.name.length > 100) fail("마을 ID/이름을 확인하세요.");
    towns.add(town.id); pos(town.position);
    for(const key of ["gold","stock","price"]) num(town[key],key,0,true);
  }
  const ids = new Set();
  for (const entity of value.entities) {
    if(!entity || typeof entity.id !== "string" || !entity.id.length || entity.id.length > 64 || ids.has(entity.id)) fail("인물 ID는 중복 없는 문자열이어야 합니다.");
    ids.add(entity.id);
    if(entity.name !== undefined && (typeof entity.name !== "string" || !entity.name.trim() || entity.name.length > 100)) fail("인물 이름은 1~100자 문자열이어야 합니다.");
    if(!Object.hasOwn(JOBS,entity.job) || !Object.hasOwn(ACTIVITIES,entity.activity) || typeof entity.alive !== "boolean") fail("직업/활동/alive를 확인하세요.");
    if (entity.external_arrival !== undefined && typeof entity.external_arrival !== "boolean") fail("external_arrival: boolean이 필요합니다.");
    for (const key of ["home_town","market_town","current_town"]) {
      num(entity[key],key,key === "current_town" ? -1 : 0,true);
      if(!towns.has(entity[key]) && !(key === "current_town" && entity[key] === -1)) fail("존재하지 않는 마을을 참조합니다.");
    }
    pos(entity.position); pos(entity.destination);
    num(entity.health,"health",0); num(entity.max_health,"max_health",.001);
    if(entity.health > entity.max_health + .01) fail("최대 체력을 초과했습니다.");
    for(const key of ["gold","cargo","insight","kills","weapon"]) num(entity[key],key,0,true);
    num(entity.hostile_seconds,"hostile_seconds",0);
    if(!entity.weights) fail("weights가 필요합니다.");
    for(const key of ["greed","violence","wisdom"]) { num(entity.weights[key],key,0); if(entity.weights[key] > 1) fail("가중치는 0~1이어야 합니다."); }
  }
  const townRef = (id, optional=false) => {num(id,"마을 참조",optional?-1:0,true);if(!towns.has(id)&&!(optional&&id===-1))fail("존재하지 않는 마을 참조입니다.");};
  const reports = values => {
    if(!Array.isArray(values)||values.length>towns.size)fail("소식 배열을 확인하세요.");
    const seen=new Set();
    for(const report of values) {
      if(!report)fail("소식 객체가 필요합니다.");townRef(report.town_id);
      if(seen.has(report.town_id))fail("소식의 마을이 중복되었습니다.");seen.add(report.town_id);
      for(const key of ["residents","gold","stock","price"])num(report[key],key,0,true);
      for(const key of ["safety","learning"]){num(report[key],key,0);if(report[key]>1)fail("소식 가중치 오류입니다.");}
      num(report.observed_at,"observed_at",0);if(report.observed_at>world.time_seconds+.01)fail("미래 시각의 소식입니다.");
    }
  };
  for(const key of ["letters_delivered","migrations"])if(world[key]!==undefined)num(world[key],key,0,true);
  for(const town of value.towns) {
    if(town.half_extent!==undefined)num(town.half_extent,"half_extent",1);
    if(town.housing_capacity!==undefined)num(town.housing_capacity,"housing_capacity",0,true);
    if(town.known_reports!==undefined)reports(town.known_reports);
  }
  const houses=value.houses===undefined?[]:value.houses,houseIds=new Set(),owners=new Set();
  if(!Array.isArray(houses)||houses.length>10000)fail("주택 배열을 확인하세요.");
  for(const house of houses) {
    if(!house)fail("주택 객체가 필요합니다.");num(house.id,"house.id",0,true);townRef(house.town_id);
    if(houseIds.has(house.id))fail("주택 ID가 중복되었습니다.");houseIds.add(house.id);pos(house.position);pos(house.entrance);
    for(const key of ["owner_id","reserved_by"])if(house[key]!=null&&!ids.has(house[key]))fail("주택 인물 참조 오류입니다.");
    if(house.owner_id!=null){if(owners.has(house.owner_id)||house.reserved_by!=null)fail("주택 소유·예약이 중복되었습니다.");owners.add(house.owner_id);}
  }
  for(const entity of value.entities) {
    if(entity.house_id!==undefined) {
      num(entity.house_id,"house_id",-1,true);
      if(entity.house_id!==-1){const h=houses.find(h=>h.id===entity.house_id);if(!h||h.owner_id!==entity.id||h.town_id!==entity.home_town)fail("인물 주택 소유 관계가 일치하지 않습니다.");}
    }
    if(entity.migration_target!==undefined)townRef(entity.migration_target,true);
    if(entity.known_towns!==undefined){
      if(!Array.isArray(entity.known_towns)||entity.known_towns.length>towns.size)fail("알고 있는 마을 배열 오류입니다.");
      entity.known_towns.forEach(id=>townRef(id));if(new Set(entity.known_towns).size!==entity.known_towns.length)fail("알고 있는 마을이 중복되었습니다.");
    }
  }
  const letters=value.letters===undefined?[]:value.letters,letterIds=new Set();
  if(!Array.isArray(letters)||letters.length>128)fail("편지 배열을 확인하세요.");
  for(const letter of letters) {
    if(!letter||typeof letter.id!=="string"||!letter.id||letterIds.has(letter.id)||!ids.has(letter.courier_id))fail("편지 ID 또는 전령을 확인하세요.");
    letterIds.add(letter.id);townRef(letter.origin);townRef(letter.destination);
    num(letter.sent_at,"sent_at",0);num(letter.delivered_at,"delivered_at",-1);
    if(letter.delivered_at!==-1&&letter.delivered_at<letter.sent_at)fail("편지 도착 시각 오류입니다.");reports(letter.reports);
  }
  for(const entity of value.entities)if(entity.mail_id!==undefined&&(typeof entity.mail_id!=="string"||(entity.mail_id!=="0"&&!letterIds.has(entity.mail_id))))fail("보유 편지 참조 오류입니다.");
  if(!Array.isArray(value.events) || value.events.length > 100 || value.events.some(e => typeof e !== "string" || e.length > 1000)) fail("events 문자열 배열이 필요합니다.");
  return value;
}

function summarize(snapshot) {
  const npcs = snapshot.entities.filter(e => e.job !== "monster" && e.job !== "player");
  const living = npcs.filter(e => e.alive);
  const arrivals = npcs.filter(e => e.external_arrival);
  const monsters = snapshot.entities.filter(e => e.job === "monster");
  const sum = (list, field) => list.reduce((result, entity) => result + entity[field], 0);
  return {npcs,living,arrivals,monsters,wealth:sum(living,"gold"),cargo:sum(living,"cargo"),towns:snapshot.towns.map(town => {
    const residents = living.filter(e => e.home_town === town.id);
    const present = living.filter(e => e.current_town === town.id);
    const maxHealth = sum(residents,"max_health");
    return {...town,residents,present,residentWealth:sum(residents,"gold"),insight:sum(residents,"insight"),healthPercent:maxHealth ? Math.round(sum(residents,"health") / maxHealth * 100) : 0};
  })};
}

function sampleSnapshot() {
  const towns = [{id:0,name:"새벽 정비촌",position:{x:32,y:32},gold:6000,stock:100,price:8},
    {id:1,name:"유리 시장",position:{x:2720,y:32},gold:6000,stock:100,price:12},
    {id:2,name:"경계 연구촌",position:{x:32,y:2720},gold:6000,stock:100,price:10},
    {id:3,name:"녹슨 항구",position:{x:-2656,y:32},gold:6000,stock:100,price:11},
    {id:4,name:"바람 교역소",position:{x:32,y:-2656},gold:6000,stock:100,price:13},
    {id:5,name:"황혼 공방촌",position:{x:2720,y:2720},gold:6000,stock:100,price:10},
    {id:6,name:"푸른 쉼터",position:{x:-2656,y:2720},gold:6000,stock:100,price:14}];
  const names = ["Ethan Carter", "Oliver Bennett", "Charlotte Hayes",
    "William Brooks", "James Parker", "Amelia Reed",
    "Noah Harrison", "Henry Foster", "Emma Collins",
    "Jack Wilson", "Daniel Turner", "Sophie Clarke",
    "Lucas Morgan", "George Taylor", "Olivia Wright",
    "Benjamin Scott", "Samuel Evans", "Grace Walker",
    "Alexander Hughes", "Thomas Mitchell", "Lily Anderson",
    "Charles Cooper", "Jacob Edwards", "Alice Ward",
    "Nathan Bailey", "Arthur Thompson", "Isla Richardson",
    "Edward Morris", "Max Reynolds", "Lucy Shaw",
    "Michael Lewis", "Joseph Fletcher", "Emily Watson",
    "Oscar Hamilton", "Matthew Wood", "Chloe Palmer",
    "David Spencer", "Freddie Graham", "Hannah Russell",
    "Andrew Dixon", "Leo Hart", "Ruby Sinclair",
    "Ryan West", "Sebastian Ellis", "Eleanor Knight",
    "Owen Marshall", "Isaac Dawson", "Abigail Stone"];
  const firstNames=["Aiden","Ella","Caleb","Mia","Dylan","Zoe","Connor","Nora","Aaron","Hazel","Evan","Ivy","Finn","Clara","Hugo","Rose","Liam","Violet","Miles","Stella","Theo","Audrey","Wyatt","Claire"];
  const lastNames=["Whitmore","Ashford","Prescott","Hawthorne","Kingsley","Fairfax","Langley"];
  const houses=[];
  for(const town of towns) {
    town.half_extent=768;town.housing_capacity=40;
    town.known_reports=[{town_id:town.id,residents:30,gold:town.gold,stock:town.stock,price:town.price,safety:1,learning:.25+(town.id*3%7)*.11,observed_at:0}];
    let lot=0;
    for(let cy=-2;cy<2;cy++)for(let cx=-2;cx<2;cx++){
      if(cx===0&&cy===0)continue;
      for(let j=0;j<2;j++)for(let i=0;i<2;i++){
        if(lot++%3===2)continue;
        const x=town.position.x-32+cx*384+91+i*148,y=town.position.y-32+cy*384+91+j*148;
        houses.push({id:houses.length,town_id:town.id,position:{x,y},entrance:{x:x+45,y:town.position.y-32+cy*384+(j===0?70:370)},owner_id:null,reserved_by:null});
      }
    }
  }
  const entities = [];
  let id=1,residentIndex=0;
  const make = (job,home,x,y) => {
    const identifier=String(id++);
    const extra=residentIndex-names.length;
    const name=job==="player"?"현장 요원":job==="monster"?`고장 드론 ${identifier}`:names[residentIndex]??`${firstNames[extra%24]} ${lastNames[Math.floor(extra/24)%7]}`;
    if(!["player","monster"].includes(job))residentIndex++;
    return {id:identifier,name,job,activity:"travel",alive:true,home_town:home,current_town:Math.abs(x-towns[home].position.x)<=768&&Math.abs(y-towns[home].position.y)<=768?home:-1,market_town:home,position:{x,y},destination:{x,y},health:100,max_health:100,gold:job==="monster"?0:60,cargo:job==="merchant"?3:0,insight:0,kills:0,weapon:0,weights:{greed:job==="merchant"?.9:.45,violence:job==="raider"?.9:.08,wisdom:job==="seeker"?.95:job==="courier"?.6:.2},hostile_seconds:0,house_id:-1,migration_target:-1,mail_id:"0",known_towns:job==="monster"?[]:[home]};
  };
  entities.push(make("player",0,32,32));
  for(const town of towns) {
    for(let i=0;i<30;i++){
      const job=i<10?"hunter":i<18?"merchant":i<22?"raider":i<28?"seeker":"courier";
      const house=houses[town.id*40+i],p=i<6||job==="courier"?{x:town.position.x+(i%3-1)*13,y:town.position.y+Math.floor(i%6/3)*16}:house.entrance;
      const person=make(job,town.id,p.x,p.y);person.house_id=house.id;house.owner_id=person.id;entities.push(person);
    }
    for(let i=0;i<10;i++) entities.push(make("monster",town.id,town.position.x+1152+i*24,town.position.y));
  }
  return {type:"world_snapshot",schema_version:1,session_id:"demo",sequence:1,sent_at_ms:Date.now(),world:{seed:"sample-20261020",time_seconds:0,paused:false,pk:false,trades:0,respawns:0,letters_delivered:0,migrations:0},towns,entities,houses,letters:[],events:["[0초] 마을 7곳 · 주민 210명 · 주택 280채. 소식은 전령과 방문 NPC가 전합니다."]};
}

if(typeof module !== "undefined" && module.exports) module.exports = {validateSnapshot,summarize,sampleSnapshot,cityClockLabel};

if(typeof document !== "undefined") {
  const $ = id => document.getElementById(id);
  const nf = new Intl.NumberFormat("ko-KR",{maximumFractionDigits:0});
  const fmt = n => nf.format(n);
  let snapshot=null,stats=null,mode="live",kind="npc",selected=null,revision=null,receivedAt=null,serverAvailable=false;
  const put = (id,value) => {$(id).textContent=value;};
  const node = (tag,text,className) => {const e=document.createElement(tag); if(text!==undefined)e.textContent=text;if(className)e.className=className;return e;};
  const townName = id => snapshot?.towns.find(t=>t.id===id)?.name || "야외";
  const stageName = stage => Object.hasOwn(INDOOR_STAGES,stage) ? INDOOR_STAGES[stage] : "실내";
  const playerInterior = person => {
    const stage = snapshot?.world.player_stage;
    if (person?.job !== "player" || !stage || stage === "open_world") return "";
    return `${townName(person.current_town)} · ${stageName(stage)}`;
  };
  const personName = person => person.name || JOBS[person.job];
  const money = value => `${fmt(value)} Cr`;
  document.querySelector(".endpoint").textContent=location.protocol==="file:"?"오프라인 HTML":location.host;

  function clearSnapshot() {
    snapshot=null;stats=null;selected=null;receivedAt=null;revision=null;
    for(const id of ["npc-count","monster-count","wealth-count","trade-count"]) put(id,"—");
    put("npc-alive","플레이어 제외");put("monster-alive","고장 드론");
    put("cargo-count","보유 부품 —");put("respawn-count","부활 —회");
    put("world-clock","00:00");put("world-state","스냅샷을 기다리는 중");
    put("city-clock","");put("player-stage","");
    put("session-label","세션 —");put("filtered-count","0명");put("selected-id","선택 없음");
    $("towns").replaceChildren(node("div","수신한 마을 상태가 없습니다.","empty panel"));
    $("town-filter").replaceChildren(new Option("모든 거점",""));
    $("world-map").replaceChildren();
    $("person-detail").className="empty";put("person-detail","지도나 인물 목록에서 관찰할 대상을 선택하세요.");
    $("events").replaceChildren(node("li","사건 기록 대기 중"));
    $("letters").replaceChildren(node("li","편지 기록 대기 중"));
    put("postal-state","배달 완료 — · 이사 완료 —");
    const tr=node("tr"),td=node("td","JSON 메시지를 수신하면 인물이 표시됩니다.","empty");
    td.colSpan=8;tr.append(td);$("entity-rows").replaceChildren(tr);
  }

  function showStatus() {
    const age=receivedAt===null?Infinity:Date.now()-receivedAt;
    const dot=$("connection-dot"); dot.className="dot";
    if(mode!=="live") {
      put("connection-label",mode==="demo"?"샘플 모드":"수동 JSON");
      put("notice",mode==="demo"?"샘플 데이터입니다. 실시간 버튼을 누르면 게임 메시지 수신으로 돌아갑니다.":"직접 수신한 JSON을 표시하고 있습니다. 실시간 버튼으로 게임 수신을 재개하세요.");
      $("notice").className="notice warning";
    } else {
      const fresh=serverAvailable && age < 5000;
      dot.classList.add(fresh?"connected":"stale");
      put("connection-label",fresh?"수신 중":snapshot?"수신 중단":"메시지 대기");
      put("notice",fresh?`실시간 상태 · ${snapshot.world.paused?"게임 일시정지":"시뮬레이션 진행 중"} · 최신 JSON #${snapshot.sequence}`:snapshot?(serverAvailable?"새 메시지가 5초 이상 도착하지 않았습니다. 마지막 수신 상태를 표시합니다.":"수신 서버에 연결할 수 없습니다. 마지막 수신 상태를 표시합니다."):serverAvailable?"서버 준비 완료. 모니터링 기능을 포함해 게임을 빌드하고 실행하면 상태가 표시됩니다.":"monitoring/start_monitor.cmd를 실행하세요. 아직 수신한 게임 상태가 없습니다.");
      $("notice").className=fresh?"notice":"notice warning";
    }
    put("received-time",receivedAt===null?"아직 수신한 JSON이 없습니다.":`마지막 수신 ${new Date(receivedAt).toLocaleTimeString("ko-KR")} · ${Math.max(0,Math.floor(age/1000))}초 전`);
    $("live-button").classList.toggle("active",mode==="live");
    $("demo-button").classList.toggle("active",mode==="demo");
  }

  function renderTowns() {
    const container=$("towns");container.replaceChildren();
    for(const town of stats.towns) {
      const card=node("article",undefined,"panel town");
      const heading=node("div",undefined,"town-title");heading.append(node("h2",town.name),node("span",`[${fmt(town.position.x)}, ${fmt(town.position.y)}]`));card.append(heading);
      const grid=node("div",undefined,"town-stats");
      for(const [label,value] of [["시장 자금",money(town.gold)],["부품 재고",`${fmt(town.stock)}개`],["매입 단가",`${town.price} Cr`]]) {const c=node("div");c.append(node("small",label),node("strong",value));grid.append(c);}card.append(grid);
      const residents=node("div",undefined,"town-residents");
      for(const [label,value] of [["생존 소속 / 체류",`${town.residents.length} / ${town.present.length}명`],["주민 체력",`${town.healthPercent}%`],["주민 자산",money(town.residentWealth)]]) {const c=node("span",`${label} `);c.append(node("b",value));residents.append(c);}card.append(residents);
      const pills=node("div",undefined,"job-pills");for(const job of ["hunter","merchant","raider","seeker","courier"])pills.append(node("span",`${JOBS[job]} ${town.residents.filter(e=>e.job===job).length}`));pills.append(node("span",`깨달음 ${town.insight}`));card.append(pills);
      if(snapshot.houses){
        const homes=snapshot.houses.filter(h=>h.town_id===town.id);
        card.append(node("p",`주택 ${homes.filter(h=>h.owner_id!=null).length}/${homes.length}채 · 입주 예약 ${homes.filter(h=>h.reserved_by!=null).length}채 · 소식 ${town.known_reports?.length??0}곳`,"muted"));
      }
      container.append(card);
    }
    const current=$("town-filter").value;
    $("town-filter").replaceChildren(new Option("모든 거점",""),...snapshot.towns.map(t=>new Option(t.name,String(t.id))));
    $("town-filter").value=current;
  }

  function renderDetail() {
    const person=snapshot.entities.find(e=>e.id===selected),target=$("person-detail");
    target.replaceChildren();
    if(!person) {target.className="empty";target.textContent="지도나 인물 목록에서 관찰할 대상을 선택하세요.";put("selected-id","선택 없음");return;}
    target.className="";put("selected-id",`#${person.id}`);
    const top=node("div",undefined,"detail-top");top.append(node("strong",personName(person)),node("span",`${JOBS[person.job]} · ${person.alive?ACTIVITIES[person.activity]:"사망"}`,"tag"));target.append(top);
    const grid=node("div",undefined,"detail-grid");
    for(const [label,value] of [["체력",`${fmt(person.health)} / ${fmt(person.max_health)}`],["자산",money(person.gold)],["깨달음",fmt(person.insight)],["거점",townName(person.home_town)],["현재 장소",playerInterior(person)||townName(person.current_town)],["처치 / 부품",`${person.kills} / ${person.cargo}`]]) {const cell=node("div");cell.append(node("small",label),node("b",value));grid.append(cell);}target.append(grid);
    if(person.external_arrival)target.append(node("p","엔딩 이후 외부에서 유입된 주민","muted"));
    const weights=node("div",undefined,"weights");for(const [key,label] of [["greed","자산"],["violence","약탈"],["wisdom","깨달음"]])weights.append(node("span",`${label} ${person.weights[key].toFixed(2)}`));target.append(weights);
    const aiNodes={wander:"배회",idle:"정지 / 군집 대기",interact:"상호작용 대기",task:"직업 활동 / 전투·회복",separate:"군집에서 흩어지는 중"};
    if(Object.hasOwn(aiNodes,person.ai_node))target.append(node("p",`AI 행동: ${aiNodes[person.ai_node]}`,"muted"));
    if(person.house_id>=0){
      const house=snapshot.houses?.find(h=>h.id===person.house_id);
      target.append(node("p",`거주 주택 #${person.house_id+1}${house?` · 현관 [${fmt(house.entrance.x)}, ${fmt(house.entrance.y)}]`:""}`,"muted"));
    }
    if(person.known_towns)target.append(node("p",`들은 소식: ${person.known_towns.map(townName).join(", ")||"없음"}`,"muted"));
    if(person.migration_target>=0)target.append(node("p",`이사 중 → ${townName(person.migration_target)}`,"muted"));
    if(person.mail_id&&person.mail_id!=="0")target.append(node("p",`운반 편지 #${person.mail_id}`,"muted"));
  }

  function renderTable() {
    if(!snapshot)return;
    const search=$("search").value.trim().toLowerCase(),town=$("town-filter").value,job=$("job-filter").value;
    const list=snapshot.entities.filter(e=>(kind==="all" || (kind==="npc" ? !["monster","player"].includes(e.job):e.job===kind)) && (town==="" || String(e.home_town)===town) && (!job||e.job===job) && (!search||(`${e.name || ""} #${e.id} ${JOBS[e.job]} ${e.job}`).toLowerCase().includes(search)));
    const sort=$("sort").value;
    list.sort((a,b)=>sort==="gold"?b.gold-a.gold:sort==="health"?a.health/a.max_health-b.health/b.max_health:sort==="insight"?b.insight-a.insight:a.id.localeCompare(b.id,undefined,{numeric:true}));
    put("filtered-count",`${fmt(list.length)}명`);
    const tbody=$("entity-rows");tbody.replaceChildren();
    if(!list.length){const tr=node("tr"),td=node("td","조건에 맞는 인물이 없습니다.","empty");td.colSpan=8;tr.append(td);tbody.append(tr);return;}
    for(const person of list) {
      const tr=node("tr");tr.dataset.id=person.id;tr.classList.toggle("selected",person.id===selected);tr.tabIndex=0;tr.setAttribute("aria-label",`${personName(person)} #${person.id} ${JOBS[person.job]} 관찰`);
      const identity=node("td"),name=node("div",undefined,"entity-name"),dot=node("i",undefined,person.job),text=node("div");text.append(node("strong",personName(person)),node("small",`#${person.id} · ${JOBS[person.job]}${person.external_arrival?" · 외부 유입":""}`));name.append(dot,text);identity.append(name);tr.append(identity,node("td",townName(person.home_town)));
      const action=node("td");action.append(node("span",person.alive?ACTIVITIES[person.activity]:"사망",`activity ${person.activity}`));tr.append(action);
      const hp=node("td",undefined,"hp-cell"),track=node("div",undefined,"hp-track"),bar=node("div",undefined,person.health/person.max_health<.4?"low":"");bar.style.width=`${Math.max(0,Math.min(100,person.health/person.max_health*100))}%`;track.append(bar);hp.append(node("span",`${fmt(person.health)} / ${fmt(person.max_health)}`),track);tr.append(hp);
      for(const value of [money(person.gold),fmt(person.cargo),fmt(person.insight),playerInterior(person)||`${fmt(person.position.x)}, ${fmt(person.position.y)}`])tr.append(node("td",value,"number"));
      const choose=()=>{selected=person.id;renderDetail();renderTable();renderMap();};tr.addEventListener("click",choose);tr.addEventListener("keydown",e=>{if(e.key==="Enter"||e.key===" "){e.preventDefault();choose();}});tbody.append(tr);
    }
  }

  function renderMap() {
    const svg=$("world-map");svg.replaceChildren();
    const ns="http://www.w3.org/2000/svg",create=(tag,attrs,text)=>{const e=document.createElementNS(ns,tag);Object.entries(attrs).forEach(([k,v])=>e.setAttribute(k,v));if(text)e.textContent=text;return e;};
    const all=[...snapshot.towns,...snapshot.entities];
    const xs=all.map(e=>e.position.x),ys=all.map(e=>e.position.y);
    for(const town of snapshot.towns){const e=town.half_extent??78;xs.push(town.position.x-e,town.position.x+e);ys.push(town.position.y-e,town.position.y+e);}
    const minX=Math.min(...xs)-110,maxX=Math.max(...xs)+110,minY=Math.min(...ys)-110,maxY=Math.max(...ys)+110;
    const scale=Math.min(530/(maxX-minX),210/(maxY-minY));
    const px=x=>45+(530-(maxX-minX)*scale)/2+(x-minX)*scale,py=y=>35+(210-(maxY-minY)*scale)/2+(y-minY)*scale;
    for(let x=45;x<=575;x+=53)svg.append(create("line",{x1:x,x2:x,y1:25,y2:265,stroke:"#22333f","stroke-width":.5}));
    for(let y=25;y<=265;y+=40)svg.append(create("line",{x1:45,x2:575,y1:y,y2:y,stroke:"#22333f","stroke-width":.5}));
    for(const town of snapshot.towns){const x=px(town.position.x),y=py(town.position.y),extent=(town.half_extent??78)*scale;svg.append(create("rect",{x:x-extent,y:y-extent,width:extent*2,height:extent*2,fill:"#63dddf08",stroke:"#39777a","stroke-dasharray":"3 4"}),create("text",{x,y:y-extent-4,fill:"#93c2cb","font-size":10,"text-anchor":"middle"},town.name));}
    for(const house of snapshot.houses??[]){
      const home=create("rect",{x:px(house.position.x)-1.6,y:py(house.position.y)-1.6,width:3.2,height:3.2,fill:house.owner_id===selected?"#fff":house.owner_id?"#4f847d":"#364854"});
      home.append(create("title",{},`집 #${house.id+1} · ${house.owner_id?`주인 #${house.owner_id}`:"빈집"}`));svg.append(home);
    }
    for(const person of snapshot.entities) {
      const circle=create("circle",{cx:px(person.position.x),cy:py(person.position.y),r:person.id===selected?6:person.job==="monster"?2.7:4,fill:COLORS[person.job],opacity:person.alive?1:.3,stroke:person.id===selected?"white":"none","stroke-width":1.5,class:"map-dot",tabindex:0,"aria-label":`${personName(person)} #${person.id} ${JOBS[person.job]}`});circle.append(create("title",{},`${personName(person)} #${person.id} ${JOBS[person.job]} · ${ACTIVITIES[person.activity]}`));
      const interior = playerInterior(person);
      if (interior) {
        circle.setAttribute("aria-label", `${personName(person)} · ${interior}`);
        circle.querySelector("title").textContent = `${personName(person)} · ${interior}`;
        svg.append(create("text", {
          x: px(person.position.x), y: py(person.position.y) + 15, fill: COLORS.player,
          "font-size": 10, "text-anchor": "middle", "pointer-events": "none",
        }, stageName(snapshot.world.player_stage)));
      }
      const choose=()=>{selected=person.id;renderDetail();renderTable();renderMap();};circle.addEventListener("click",choose);circle.addEventListener("keydown",e=>{if(e.key==="Enter"){choose();}});svg.append(circle);
    }
  }

  function applySnapshot(value,timestamp) {
    validateSnapshot(value);snapshot=value;receivedAt=timestamp;stats=summarize(snapshot);
    if(!snapshot.entities.some(e=>e.id===selected)) selected=stats.npcs[0]?.id || null;
    const ending = snapshot.world.ending_complete;
    put("npc-count",fmt(stats.living.length));
    put("npc-alive",`사망 ${fmt(stats.npcs.length-stats.living.length)}명${ending ? ` · 누적 외부 유입 ${fmt(stats.arrivals.length)}명` : ""}`);
    put("monster-count",fmt(stats.monsters.length));put("monster-alive",`생존 ${stats.monsters.filter(e=>e.alive).length}기 · 사냥터 전체`);
    put("wealth-count",fmt(stats.wealth));put("cargo-count",`Cr · 보유 부품 ${fmt(stats.cargo)}개`);put("trade-count",`${fmt(snapshot.world.trades)}회`);put("respawn-count",`부활 ${fmt(snapshot.world.respawns)}회`);
    const seconds=Math.floor(snapshot.world.time_seconds);put("world-clock",`${Math.floor(seconds/60).toString().padStart(2,"0")}:${(seconds%60).toString().padStart(2,"0")}`);
    const endingLabel = ending === undefined ? "" : ending ? "엔딩 완료 · " : "프로젝트 가동 · ";
    put("world-state",`${endingLabel}${snapshot.world.paused?"일시정지":"세계 진행 중"} · PK ${snapshot.world.pk?"켜짐":"꺼짐"}`);
    put("city-clock",cityClockLabel(snapshot.world.city_minute));
    const interior = playerInterior(snapshot.entities.find(e=>e.job==="player"));
    put("player-stage",interior ? `플레이어 실내 · ${interior}` : "");
    put("session-label",`세션 ${snapshot.session_id} · #${snapshot.sequence}`);
    $("events").replaceChildren(...snapshot.events.slice(0,4).map(e=>node("li",e)));if(!snapshot.events.length)$("events").append(node("li","아직 사건이 없습니다."));
    renderTowns();renderTable();renderMap();renderDetail();renderLetters();showStatus();
  }

  function renderLetters() {
    const list=$("letters");list.replaceChildren();
    put("postal-state",`배달 완료 ${snapshot.world.letters_delivered??0}건 · 이사 완료 ${snapshot.world.migrations??0}건`);
    for(const letter of [...(snapshot.letters??[])].reverse().slice(0,8)){
      const courier=snapshot.entities.find(e=>e.id===letter.courier_id);
      list.append(node("li",`#${letter.id} ${townName(letter.origin)} → ${townName(letter.destination)} · ${courier?personName(courier):letter.courier_id} · ${letter.delivered_at<0?"배달 중":`${Math.floor(letter.delivered_at-letter.sent_at)}초 후 도착`} · 소식 ${letter.reports.length}건`));
    }
    if(!list.children.length)list.append(node("li","아직 발송된 편지가 없습니다. 전령이 이동하면 소식이 전달됩니다."));
  }

  async function poll() {
    if(mode==="live") {
      const controller=new AbortController(),timeout=setTimeout(()=>controller.abort(),2000);
      try {
        const response=await fetch("/api/snapshot",{cache:"no-store",signal:controller.signal});if(!response.ok)throw new Error("수신 서버 오류");const packet=await response.json();
        if(mode==="live") {serverAvailable=true;if(packet.snapshot && (packet.revision!==revision || packet.snapshot.session_id!==snapshot?.session_id)){applySnapshot(packet.snapshot,packet.received_at_ms);revision=packet.revision;}else if(packet.snapshot){receivedAt=packet.received_at_ms;}}
      } catch(error) {if(mode==="live")serverAvailable=false;} finally {clearTimeout(timeout);}
    }
    showStatus();setTimeout(poll,500);
  }

  $("live-button").addEventListener("click",()=>{mode="live";clearSnapshot();showStatus();});
  $("demo-button").addEventListener("click",()=>{mode="demo";applySnapshot(sampleSnapshot(),Date.now());});
  $("json-button").addEventListener("click",()=>{$("json-error").textContent="";$("json-dialog").showModal();});
  $("current-json").addEventListener("click",()=>{if(snapshot)$("json-input").value=JSON.stringify(snapshot,null,2);});
  $("json-file").addEventListener("change",async event=>{const file=event.target.files[0];if(file){if(file.size>262144){put("json-error","JSON 파일은 256 KiB 이하여야 합니다.");return;}$("json-input").value=await file.text();}});
  $("receive-json").addEventListener("click",async()=>{try {const text=$("json-input").value;if(new TextEncoder().encode(text).length>262144)throw new Error("JSON은 256 KiB 이하여야 합니다.");const value=validateSnapshot(JSON.parse(text));if(location.protocol!=="file:"){const response=await fetch("/api/snapshot",{method:"POST",headers:{"Content-Type":"application/json"},body:JSON.stringify(value)});const result=await response.json();if(!response.ok)throw new Error(result.error);}mode="manual";applySnapshot(value,Date.now());$("json-dialog").close();}catch(error){put("json-error",error.message);}});
  $("export-button").addEventListener("click",()=>{if(!snapshot)return;const url=URL.createObjectURL(new Blob([JSON.stringify(snapshot,null,2)],{type:"application/json"})),a=node("a");a.href=url;a.download="world_snapshot.json";a.click();setTimeout(()=>URL.revokeObjectURL(url),1000);});
  document.querySelectorAll("[data-kind]").forEach(button=>button.addEventListener("click",()=>{kind=button.dataset.kind;document.querySelectorAll("[data-kind]").forEach(b=>b.classList.toggle("active",b===button));renderTable();}));
  for(const id of ["search","town-filter","job-filter","sort"])$(id).addEventListener("input",renderTable);
  poll();
}
