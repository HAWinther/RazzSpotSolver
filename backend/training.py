"""Frozen, observable-only decisions for explicitly scoped local training checks."""
import json
import hashlib
from .store import WORKSPACE, get_job
from .models import normalize_spot


def decision_probe(job, internal, street=None, previous=False):
    hero = internal["hero"]
    history = internal["history"]
    if previous:
        events = [e for e in history.split(";") if e]
        positions = [i for i,e in enumerate(events) if int(e.split(":")[1]) == hero]
        if not positions:
            return None
        index = positions[-1]
        street = int(events[index].split(":")[0])
        history = ";".join(events[:index]) + (";" if index else "")
    if street not in {5,6,7}:
        return None
    hands = internal["hands"]
    private = sorted([hands[hero][0] // 4, hands[hero][1] // 4])
    if street == 7:
        private.append(hands[hero][6] // 4)
    probe = dict(hero=hero, street=street, history=history, private=private,
                 sixth=[hands[0][5] // 4, hands[1][5] // 4] if street >= 6 else None)
    probe["id"] = hashlib.sha256(json.dumps(probe,sort_keys=True).encode()).hexdigest()[:20]
    return probe


def saved_decisions(identifier):
    source = get_job(identifier)
    ancestors, pending = set(), [identifier]
    candidates = [(p,0,2) for p in source.get("local_cases",[])]
    while pending and len(ancestors)<100:
        key = pending.pop()
        if key in ancestors:
            continue
        try:
            job = get_job(key)
        except FileNotFoundError:
            continue
        if normalize_spot(job["spot"]) != normalize_spot(source["spot"]):
            continue
        ancestors.add(key)
        pending.extend(k for k in [job.get("resume_job"),job.get("training_source_job")] if k)
    for path in (WORKSPACE / "sessions").glob("*.json"):
        session = json.loads(path.read_text())
        if session.get("job_id") not in ancestors:
            continue
        records = session.get("training_decisions",[])
        if records:
            candidates.extend((r["probe"],r.get("local_regret",0),0 if session["job_id"]==identifier else 1) for r in records)
        elif session.get("last_feedback",{}):
            probe = decision_probe(source, session["internal"], previous=True)
            if probe:
                candidates.append((probe,session["last_feedback"].get("local_regret",0),0 if session["job_id"]==identifier else 1))
    unique = {}
    for probe, regret, priority in candidates:
        key = probe["id"]
        if key not in unique or (priority,-regret) < (unique[key][2],-unique[key][1]):
            unique[key] = (probe,regret,priority)
    ranked = sorted(unique.values(),key=lambda x:(x[2],-x[1]))
    return [p for p,_,_ in ranked[:8]], len(ranked)
