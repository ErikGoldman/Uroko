#!/usr/bin/env python3
"""Sends the same requests to C++'s debug server and to Rattle's, over the same registry, and compares the answers.

    compare.py CPP_SERVER RATTLE_SERVER

Each server is a program that prints its port and serves until it is killed: `compare_server.cpp` and
`../example`. Their registries hold the same components and entities, but C++'s has internal entities that
Rattle's lacks, so ids differ. Ids are replaced by names before answers are compared, and each side's internal
entities are dropped from its lists. Headers are compared byte for byte, but for the body's length, and bodies as JSON with
their keys in order.

To run it, from the repository's root, with OUT any scratch folder. The C++ library was deleted after commit d5cca47,
which has the fixes that `main` lacks, so it is built from that commit:

    git worktree add OUT/cpp-source d5cca47
    cmake -S OUT/cpp-source -B OUT/cpp -DASHIATO_ENABLE_DEBUG_SERVER=ON -DASHIATO_BUILD_TESTING=OFF
    cmake --build OUT/cpp --target ashiato
    g++ -std=c++17 -DASHIATO_ENABLE_DEBUG_SERVER=1 -IOUT/cpp-source/include rattle/debug_server/cpp/compare_server.cpp \
        OUT/cpp/libashiato.a -lpthread -o OUT/compare_server
    (cd rattle && bazel build //debug_server/example:compare_server)
    python3 rattle/debug_server/cpp/compare.py OUT/compare_server rattle/bazel-bin/debug_server/example/compare_server
"""

import json
import socket
import subprocess
import sys

# The debugger's own queries, from `tools/debugger/debugger_core.cpp`.
ENTITIES = "query Entities { entities { id index version kind displayName } }"
SINGLETONS = ("query Singletons { singletons { entity { id index version kind displayName } component { component name tag "
              "singleton dirty debugValue fields { name type value } } } }")
JOBS = ("query Jobs { jobs { id name order structural singleThread maxThreads minEntitiesPerThread matchingEntityCount "
        "reads { component name singleton } writes { component name singleton } accesses { component name singleton } "
        "without { component name singleton } } }")
TAGS = "query RegisteredTags { registeredTags { component name } }"
SERVER_NAME = "query ServerName { serverName }"
ENTITY = ("query EntityDetail($id: ID!) { entity(id: $id) { id index version kind displayName components { component name "
          "tag singleton dirty debugValue fields { name type value } } matchingJobs { id name } } }")
JOB = "query JobDetail($id: ID!) { job(id: $id) { id name matchingEntities { id } } }"
REMOVE = ("mutation RemoveComponent($entity: ID!, $component: ID!) { removeComponent(entity: $entity, component: $component) "
          "{ ok } }")
SET = ("mutation SetComponent($entity: ID!, $component: ID!, $value: JSON) { setComponent(entity: $entity, component: "
       "$component, value: $value) { component name tag singleton dirty debugValue fields { name type value } } }")

# Where Rattle differs on purpose: C++ reads `\u00e9` as `u00e9`, and shows floats with six significant digits
# where Rattle shows the shortest text that reads back as the value.
KNOWN = {"rename with escapes", "entities after escapes", "set a float that needs seven digits"}

# Each registry's internal components, which the other doesn't have: C++'s bookkeeping tags and field types, and the
# component that Rattle's registry keeps its jobs in.
INTERNAL = {"ashiato.system", "ashiato.job", "bool", "u8", "i32", "u32", "i64", "u64", "f32", "f64", "string",
            "ashiato.Job"}


def post(body, headers="Content-Type: application/json\r\n"):
    data = body.encode() if isinstance(body, str) else body
    return (f"POST /graphql HTTP/1.1\r\nHost: 127.0.0.1\r\n{headers}Content-Length: {len(data)}\r\n"
            "Connection: close\r\n\r\n").encode() + data


def lower_case_length(body):
    return f"POST /graphql HTTP/1.1\r\ncontent-length: {len(body)}\r\n\r\n{body}".encode()


def graphql(query, variables=None):
    payload = {"query": query}
    if variables is not None:
        payload["variables"] = variables
    return post(json.dumps(payload))


def ask(port, request):
    with socket.create_connection(("127.0.0.1", port), timeout=3) as connection:
        connection.sendall(request)
        answer = b""
        while True:
            try:
                chunk = connection.recv(65536)
            except (ConnectionResetError, socket.timeout):
                break
            if not chunk:
                break
            answer += chunk
        return answer


class Server:
    def __init__(self, program):
        self.process = subprocess.Popen([program], stdout=subprocess.PIPE)
        self.port = int(self.process.stdout.readline())
        self.labels = {}
        self.ids = {}

    def learn(self):
        """Names each entity by its display name, or by its kind and place among those without one."""
        entities = json.loads(split(ask(self.port, graphql(ENTITIES)))[1])["data"]["entities"]
        unnamed = 0
        for entity in entities:
            label = entity.get("displayName")
            if label is None:
                unnamed += 1
                label = f"unnamed {unnamed}"
            self.labels[entity["id"]] = label
            self.ids[label] = entity["id"]
        singletons = json.loads(split(ask(self.port, graphql(SINGLETONS)))[1])["data"]["singletons"]
        holder = singletons[0]["entity"]["id"]
        self.labels[holder] = "holder"
        self.ids["holder"] = holder

    def stop(self):
        self.process.kill()


def split(answer):
    head, _, body = answer.partition(b"\r\n\r\n")
    return head, body


def normalized(server, value, key=None):
    """Ids become labels, an index becomes `index` once checked against its id, and C++'s internal entities go."""
    if isinstance(value, dict):
        if "id" in value and "index" in value:
            bits = int(value["id"])
            assert value["index"] == bits % 2**32 and value["version"] == bits // 2**32, value
            # C++ calls the holder of singletons a user entity, though the debugger takes it for a system one, as
            # Rattle says it is, and lists it only among all entities.
            if server.labels.get(value["id"]) == "holder" and value.get("kind") == "User":
                value = {**value, "kind": "System"}
        return {k: ("<index>" if k == "index" else normalized(server, v, k)) for k, v in value.items()}
    if isinstance(value, list):
        kept = [item for item in value if not is_internal(server, item)]
        return [normalized(server, item, key) for item in kept]
    if key in ("id", "component") and isinstance(value, str):
        return server.labels.get(value, f"<unknown {value}>")
    return value


def is_internal(server, item):
    if not isinstance(item, dict):
        return False
    label = item.get("displayName") or item.get("name")
    return label in INTERNAL and server.labels.get(item.get("id", item.get("component"))) in INTERNAL


def requests(server):
    """Each case's name and request, with ids filled in from the server's own registry."""
    ids = server.ids
    entity = lambda label: graphql(ENTITY, {"id": ids[label]})
    sets = lambda label, component, value: graphql(SET, {"entity": ids[label], "component": ids[component], "value": value})
    removes = lambda label, component: graphql(REMOVE, {"entity": ids[label], "component": ids[component]})
    return [
        ("entities", graphql(ENTITIES)),
        ("server name", graphql(SERVER_NAME)),
        ("singletons", graphql(SINGLETONS)),
        ("jobs", graphql(JOBS)),
        ("registered tags", graphql(TAGS)),
        ("entity ball 1", entity("ball 1")),
        ("entity ball 2", entity("ball 2")),
        ("entity runner", entity("runner??")),
        ("entity unnamed", entity("unnamed 1")),
        ("entity of a component", entity("Position")),
        ("entity holder", entity("holder")),
        ("entity that never lived", graphql(ENTITY, {"id": "1"})),
        ("entity id not a number", graphql(ENTITY, {"id": "abc"})),
        ("entity id as a JSON number", graphql(ENTITY, {"id": int(ids["ball 1"])})),
        ("entity inline quoted", graphql('query { entity(id: "%s") { id } }' % ids["ball 1"])),
        ("entity inline bare", graphql("query { entity(id: %s) { id } }" % ids["ball 1"])),
        ("job that isn't one", graphql(JOB, {"id": ids["ball 1"]})),
        ("job", graphql(JOB, {"id": ids["move"]})),
        ("entity of a job", entity("move")),
        ("schema", graphql("query { __schema { types { name } } }")),
        ("unsupported", graphql("query { nothing }")),
        ("body that isn't JSON", post("query { serverName }")),
        ("lower-case content-length", lower_case_length(json.dumps({"query": SERVER_NAME}))),
        ("set position", sets("ball 1", "Position", {"x": -7})),
        ("set position to a fraction", sets("ball 1", "Position", {"x": 1.5})),
        ("set position past i32", sets("ball 1", "Position", {"x": 2147483648})),
        ("set position to i32's least", sets("ball 1", "Position", {"y": -2147483648})),
        ("set position by a whole fraction", sets("ball 1", "Position", {"y": 3.0})),
        ("set an unknown field", sets("ball 1", "Position", {"z": 1})),
        ("set a string as a number", sets("ball 1", "Position", {"x": "3"})),
        ("set a value that isn't an object", sets("ball 1", "Position", 5)),
        ("set no value", graphql(SET, {"entity": ids["ball 1"], "component": ids["Position"]})),
        ("set stats past u8", sets("ball 2", "Stats", {"level": 300})),
        ("add stats from zero", sets("ball 2", "Stats", {"level": 9, "active": False})),
        ("set every stat", sets("ball 2", "Stats", {"speed": 3.25, "active": True, "level": 255, "score": 4294967295,
                                                     "debt": -9223372036854775808, "total": 4503599627370496,
                                                     "ratio": 0.5})),
        ("set a negative u32", sets("ball 2", "Stats", {"score": -1})),
        ("set a bool from a number", sets("ball 2", "Stats", {"active": 1})),
        ("rename", sets("ball 1", "DebugName", {"name": "hero"})),
        ("rename past 31 bytes", sets("unnamed 1", "DebugName", {"name": "a very long name that C++ cuts short"})),
        ("rename with escapes", sets("ball 2", "DebugName", {"name": "tab\there \"q\" \u00e9"})),
        ("entities after escapes", graphql(ENTITIES)),
        ("rename back", sets("ball 2", "DebugName", {"name": "ball"})),
        ("set a float that needs seven digits", sets("ball 2", "Stats", {"speed": 1234567.0})),
        ("add a tag", sets("ball 1", "Marked", None)),
        ("set the singleton", sets("ball 1", "GameTime", {"tick": 7})),
        ("set a component that isn't one", sets("ball 1", "ball 2", {"x": 1})),
        ("set on an entity that is dead", graphql(SET, {"entity": "1", "component": ids["Position"], "value": {"x": 1}})),
        ("remove position", removes("unnamed 1", "Position")),
        ("remove position again", removes("unnamed 1", "Position")),
        ("remove a tag", removes("ball 1", "Control\x01\x08\x0c\x1f")),
        ("remove a component that isn't one", removes("ball 1", "ball 2")),
        ("entities after edits", graphql(ENTITIES)),
        ("entity ball after edits", entity("ball 1")),
        ("singletons after edits", graphql(SINGLETONS)),
        ("options", b"OPTIONS /graphql HTTP/1.1\r\nHost: 127.0.0.1\r\nContent-Length: 0\r\n\r\n"),
        ("too long", b"POST /graphql HTTP/1.1\r\nContent-Length: 5000\r\n\r\n"),
        ("too long without a header end", b"POST /graphql HTTP/1.1\r\n" + b"x" * 5000),
    ]


def compare(cpp, rattle):
    failures = 0
    for (name, cpp_request), (_, rattle_request) in zip(requests(cpp), requests(rattle)):
        cpp_head, cpp_body = split(ask(cpp.port, cpp_request))
        rattle_head, rattle_body = split(ask(rattle.port, rattle_request))
        problems = []
        if without_length(cpp_head) != without_length(rattle_head):
            problems.append(f"headers\n    C++    {cpp_head!r}\n    Rattle {rattle_head!r}")
        if cpp_body or rattle_body:
            try:
                cpp_json = normalized(cpp, json.loads(cpp_body))
                rattle_json = normalized(rattle, json.loads(rattle_body))
            except ValueError as error:
                problems.append(f"not JSON: {error}\n    C++    {cpp_body!r}\n    Rattle {rattle_body!r}")
            else:
                if json.dumps(cpp_json) != json.dumps(rattle_json):
                    problems.append(f"bodies\n    C++    {json.dumps(cpp_json)}\n    Rattle {json.dumps(rattle_json)}")
        known = name in KNOWN
        print("ok    " if not problems else "known " if known else "DIFF  ", name, sep="")
        for problem in problems:
            print("  " + problem)
        failures += bool(problems) and not known
    return failures


def without_length(head):
    return b"\r\n".join(line for line in head.split(b"\r\n") if not line.startswith(b"Content-Length:"))


def main():
    cpp, rattle = Server(sys.argv[1]), Server(sys.argv[2])
    try:
        cpp.learn()
        rattle.learn()
        failures = compare(cpp, rattle)
    finally:
        cpp.stop()
        rattle.stop()
    print(f"{failures} unexpected differences")
    sys.exit(1 if failures else 0)


if __name__ == "__main__":
    main()
