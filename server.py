from http.server import BaseHTTPRequestHandler, HTTPServer
from urllib.parse import urlparse, parse_qs
from datetime import datetime
import json
import os


class JunctionBackend:
    def __init__(self):
        self.operator_id = "OFFICER-ALEX"
        self.zone_sector = "Junction 4 Arterial (Central)"
        self.authenticated = False
        self.ambulance_id = "AMB-101"
        self.case_id = "CASE-9042-CARDIAC"
        self.green_lane = 1
        self.ambulance_active = False
        self.ambulance_lane = 1
        self.distance_meters = 1200.0
        self.in_close_radar_350cm = False
        self.alert_800m_active = False
        self.case_verified = False
        self.next_junction_target = "Junction 5 — North Corridor (City General Hospital)"
        self.last_forward_status = ""
        self.logs = []
        self.add_log("Backend Server started. Lane 1 GREEN; Lanes 2, 3, 4 RED.", "info")

    def _now(self):
        return datetime.now().strftime("%H:%M:%S")

    def _lane_label(self, lane):
        labels = {
            1: "Lane 1 (North)",
            2: "Lane 2 (East)",
            3: "Lane 3 (South)",
            4: "Lane 4 (West)",
        }
        return labels.get(lane, "Unknown Lane")

    def add_log(self, msg, level="info"):
        t = self._now()
        self.logs.append({"time": t, "level": level, "message": msg})
        if len(self.logs) > 50:
            self.logs.pop(0)
        print(f"[{t}] [{level}] {msg}")

    def login_operator(self, op_id, sector, key):
        if not op_id or not key:
            return False, "Operator ID and Access Key are required."
        self.operator_id = op_id
        if sector:
            self.zone_sector = sector
        self.authenticated = True
        self.add_log(f"LOGIN AUTHENTICATED: {self.operator_id} connected to {self.zone_sector}.", "info")
        return True, ""

    def logout_operator(self):
        self.add_log(f"LOGOUT: {self.operator_id} signed out of {self.zone_sector}.", "warn")
        self.authenticated = False

    def update_radar(self, lane, dist_meters, is_350cm, dest):
        if 1 <= lane <= 4:
            self.ambulance_lane = lane
        if dest:
            self.next_junction_target = dest

        self.ambulance_active = True
        self.distance_meters = dist_meters

        if self.distance_meters <= 800.0:
            if not self.alert_800m_active:
                self.add_log(
                    f"ALERT (800 m): {self.ambulance_id} arrived near 800m on {self._lane_label(self.ambulance_lane)}. Verification required.",
                    "warn",
                )
            self.alert_800m_active = True

        if is_350cm or self.distance_meters <= 3.5:
            self.distance_meters = 3.5
            if not self.in_close_radar_350cm:
                self.add_log(
                    f"RADAR BEEP (350 cm): {self.ambulance_id} reached close-range radar on {self._lane_label(self.ambulance_lane)}!",
                    "alert",
                )
            self.in_close_radar_350cm = True
        else:
            self.in_close_radar_350cm = False

    def verify_case(self):
        if not self.ambulance_active:
            self.add_log("Verification ignored: No ambulance in radar zone.", "warn")
            return
        self.case_verified = True
        self.add_log(
            f"CASE VERIFIED by {self.operator_id}: {self.ambulance_id} ({self.case_id}) on {self._lane_label(self.ambulance_lane)}.",
            "info",
        )

    def set_lane_green(self, target_lane):
        if target_lane not in (1, 2, 3, 4):
            return False, "Invalid lane number."
        if self.ambulance_active and target_lane == self.ambulance_lane and not self.case_verified:
            err = f"BLOCKED: Verify ambulance case in Dashboard 2 before setting {self._lane_label(target_lane)} to GREEN."
            self.add_log(err, "alert")
            return False, err

        self.green_lane = target_lane
        others = ", ".join(f"Lane {i}" for i in range(1, 5) if i != target_lane)
        self.add_log(
            f"SIGNAL OVERRIDE ({self.operator_id}): {self._lane_label(target_lane)} set to GREEN. {others} automatically RED.",
            "info",
        )
        return True, ""

    def forward_next_junction(self, junction, note):
        if junction:
            self.next_junction_target = junction
        self.last_forward_status = f"Priority alert transmitted to {self.next_junction_target} at {self._now()}."
        self.add_log(f"NEXT JUNCTION ALERT SENT -> {self.next_junction_target} | Note: {note}", "info")

    def reset(self):
        self.ambulance_active = False
        self.distance_meters = 1200.0
        self.in_close_radar_350cm = False
        self.alert_800m_active = False
        self.case_verified = False
        self.last_forward_status = ""
        self.add_log("System reset to baseline (1200 m clear).", "info")

    def to_json(self, ok=True, error=""):
        return json.dumps({
            "ok": ok,
            "error": error,
            "operatorId": self.operator_id,
            "zoneSector": self.zone_sector,
            "authenticated": self.authenticated,
            "ambulanceId": self.ambulance_id,
            "caseId": self.case_id,
            "greenLane": self.green_lane,
            "ambulanceActive": self.ambulance_active,
            "ambulanceLane": self.ambulance_lane,
            "distanceMeters": self.distance_meters,
            "inCloseRadar350cm": self.in_close_radar_350cm,
            "alert800mActive": self.alert_800m_active,
            "caseVerified": self.case_verified,
            "nextJunctionTarget": self.next_junction_target,
            "lastForwardStatus": self.last_forward_status,
            "logs": self.logs,
        })


backend = JunctionBackend()


class RequestHandler(BaseHTTPRequestHandler):
    def _send(self, status, content_type, body):
        data = body.encode("utf-8")
        self.send_response(status)
        self.send_header("Content-Type", f"{content_type}; charset=UTF-8")
        self.send_header("Access-Control-Allow-Origin", "*")
        self.send_header("Access-Control-Allow-Methods", "GET, POST, OPTIONS")
        self.send_header("Cache-Control", "no-store")
        self.send_header("Content-Length", str(len(data)))
        self.end_headers()
        self.wfile.write(data)

    def log_message(self, format, *args):
        pass

    def do_OPTIONS(self):
        self._send(200, "text/plain", "")

    def do_GET(self):
        parsed = urlparse(self.path)
        path = parsed.path
        q = parse_qs(parsed.query)
        param = lambda k, default="": q.get(k, [default])[0]

        base_dir = os.path.dirname(os.path.abspath(__file__))

        if path in ("/", "/index.html"):
            file_path = os.path.join(base_dir, "index.html")
            if os.path.exists(file_path):
                with open(file_path, "r", encoding="utf-8") as f:
                    self._send(200, "text/html", f.read())
            else:
                self._send(404, "text/plain", f"index.html not found in {base_dir}")

        elif path == "/portal.html":
            file_path = os.path.join(base_dir, "portal.html")
            if os.path.exists(file_path):
                with open(file_path, "r", encoding="utf-8") as f:
                    self._send(200, "text/html", f.read())
            else:
                self._send(404, "text/plain", f"portal.html not found in {base_dir}")

        elif path == "/api/login":
            ok, err = backend.login_operator(param("operatorId"), param("sector"), param("key"))
            self._send(200, "application/json", backend.to_json(ok, err))

        elif path == "/api/logout":
            backend.logout_operator()
            self._send(200, "application/json", backend.to_json(True))

        elif path == "/api/state":
            self._send(200, "application/json", backend.to_json())

        elif path == "/api/action":
            cmd = param("cmd")
            ok, err = True, ""
            if cmd == "verify":
                backend.verify_case()
            elif cmd == "green":
                ok, err = backend.set_lane_green(int(param("lane", "1")))
            elif cmd == "sim800":
                backend.update_radar(int(param("lane", "1")), 800.0, False, param("dest"))
            elif cmd == "sim350":
                backend.update_radar(int(param("lane", "1")), 3.5, True, param("dest"))
            elif cmd == "step":
                dist = float(param("dist", "800"))
                backend.update_radar(int(param("lane", "1")), dist, dist <= 3.5, param("dest"))
            elif cmd == "next_junction":
                backend.forward_next_junction(param("dest"), param("note"))
            elif cmd == "dismiss_banner":
                backend.alert_800m_active = False
            elif cmd == "reset":
                backend.reset()
            self._send(200, "application/json", backend.to_json(ok, err))
        else:
            self._send(404, "text/plain", "Not Found")


if __name__ == "__main__":
    print("==========================================================")
    print(" MetroFlow Backend Server Running on http://127.0.0.1:8080")
    print("==========================================================")
    HTTPServer(("127.0.0.1", 8080), RequestHandler).serve_forever()