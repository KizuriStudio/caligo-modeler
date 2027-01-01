#!/usr/bin/env python3
import argparse
import copy
import json
import subprocess
import sys
import xml.etree.ElementTree as ET
from pathlib import Path


PINS = {
    "actions/checkout": "fbc6f3992d24b796d5a048ff273f7fcc4a7b6c09",
    "actions/setup-java": "b6effb05e454b25005698d916606bdc6ffcbf961",
    "actions/upload-artifact": "ea165f8d65b6e75b540449e92b4886f43607fa02",
    "actions/download-artifact": "d3f86a106a0bac45b974a628896c90dbdf5c8093",
    "ReactiveCircus/android-emulator-runner": "a421e43855164a8197daf9d8d40fe71c6996bb0d",
}
PUBLISH_IF = "github.event_name == 'push' && github.ref == 'refs/heads/main'"
RUBY_PARSE = (
    "require 'yaml'; require 'json'; "
    "data = YAML.safe_load_file(ARGV.fetch(0), permitted_classes: [], aliases: false); "
    "data = data.transform_keys { |key| key == true ? 'on' : key }; "
    "puts JSON.generate(data)"
)
RUBY_EMIT = "require 'yaml'; require 'json'; puts YAML.dump(JSON.parse(STDIN.read))"


def ruby_json(path):
    try:
        result = subprocess.run(
            ["ruby", "-e", RUBY_PARSE, str(path)], text=True, capture_output=True
        )
    except OSError as error:
        raise ValueError(f"Ruby Psych indisponível: {error}") from error
    if result.returncode:
        raise ValueError(result.stderr.strip() or "Ruby Psych rejeitou o YAML")
    return json.loads(result.stdout)


def policy_error(data):
    jobs = data.get("jobs", {})
    found_pins = {}
    for job in jobs.values():
        for step in job.get("steps", []):
            uses = step.get("uses")
            if uses:
                action, separator, revision = uses.partition("@")
                if not separator or PINS.get(action) != revision:
                    return 10
                found_pins[action] = found_pins.get(action, 0) + 1
    if found_pins != {action: 1 for action in PINS}:
        return 10

    build = jobs.get("build", {})
    checkout = [
        step for step in build.get("steps", [])
        if step.get("uses", "").startswith("actions/checkout@")
    ]
    if len(checkout) != 1 or checkout[0].get("with", {}).get("persist-credentials") is not False:
        return 11

    if (
        "permissions" in data
        or set(jobs) != {"build", "publish"}
        or build.get("permissions") != {"contents": "read"}
    ):
        return 12
    publish = jobs.get("publish", {})
    if publish.get("permissions") != {"contents": "write"} or any(
        name != "publish" and job.get("permissions", {}).get("contents") == "write"
        for name, job in jobs.items()
    ):
        return 12

    publish_steps = publish.get("steps", [])
    build_steps = build.get("steps", [])
    publishes_in_build = any(
        step.get("name") == "Publicar release dev"
        or "gh release upload" in step.get("run", "")
        for step in build_steps
    )
    has_download = any(
        step.get("uses", "").startswith("actions/download-artifact@")
        for step in publish_steps
    )
    has_release = any(
        step.get("name") == "Publicar release dev"
        and "gh release upload" in step.get("run", "")
        for step in publish_steps
    )
    has_upload = any(
        step.get("uses", "").startswith("actions/upload-artifact@")
        for step in build_steps
    )
    if (
        not publish
        or publish.get("needs") != "build"
        or publishes_in_build
        or not has_download
        or not has_release
        or not has_upload
    ):
        return 13
    if publish.get("if", "").strip() != PUBLISH_IF:
        return 14
    return 0


def check_junit(directory):
    reports = list(Path(directory).rglob("*.xml"))
    if not reports:
        raise ValueError(f"Nenhum XML de testes encontrado em {directory}")
    total = 0
    for report in reports:
        root = ET.parse(report).getroot()
        for suite in root.iter():
            try:
                total += int(suite.attrib.get("tests", "0"))
            except ValueError as error:
                raise ValueError(f"Atributo tests inválido em {report}") from error
    if total == 0:
        raise ValueError(f"Os XMLs em {directory} não registram testes executados")


def mutate(data, name):
    result = copy.deepcopy(data)
    jobs = result["jobs"]
    if name == "tag":
        jobs["build"]["steps"][0]["uses"] = "actions/checkout@v5"
    elif name == "sha":
        jobs["build"]["steps"][0]["uses"] = "actions/checkout@" + "0" * 40
    elif name == "checkout":
        jobs["build"]["steps"][0]["with"].pop("persist-credentials")
    elif name == "global-write":
        result["permissions"] = {"contents": "write"}
    elif name == "build-write":
        jobs["build"]["permissions"] = {"contents": "write"}
    elif name == "publish-in-build":
        publish = jobs["publish"]
        release = next(step for step in publish["steps"] if step.get("name") == "Publicar release dev")
        jobs["build"]["steps"].append(release)
        publish["steps"].remove(release)
    elif name == "no-main-condition":
        jobs["publish"].pop("if")
    return result


def self_test(path):
    try:
        original = ruby_json(path)
    except (ValueError, json.JSONDecodeError) as error:
        print(f"YAML inválido (código 2): {error}", file=sys.stderr)
        return 2
    if policy_error(original):
        print("Workflow original viola a política", file=sys.stderr)
        return 1

    expected = {
        "tag": 10,
        "sha": 10,
        "checkout": 11,
        "global-write": 12,
        "build-write": 12,
        "publish-in-build": 13,
        "no-main-condition": 14,
    }
    for name, code in expected.items():
        mutant = mutate(original, name)
        try:
            emitted = subprocess.run(
                ["ruby", "-e", RUBY_EMIT], input=json.dumps(mutant),
                text=True, capture_output=True,
            )
        except OSError as error:
            print(f"Mutante {name}: Ruby Psych indisponível: {error}", file=sys.stderr)
            return 1
        if emitted.returncode:
            print(f"Mutante {name}: não foi possível gerar YAML", file=sys.stderr)
            return 1
        try:
            parsed = ruby_json_from_text(emitted.stdout)
        except (ValueError, json.JSONDecodeError) as error:
            print(f"Mutante {name}: YAML inválido: {error}", file=sys.stderr)
            return 1
        actual = policy_error(parsed)
        if actual != code:
            print(f"Mutante {name}: esperado {code}, recebido {actual}", file=sys.stderr)
            return 1
    print("CI policy: workflow válido; 7 mutantes YAML válidos rejeitados com os códigos esperados.")
    return 0


def ruby_json_from_text(yaml_text):
    try:
        result = subprocess.run(
            ["ruby", "-e", "require 'yaml'; require 'json'; "
             "data = YAML.safe_load(STDIN.read, permitted_classes: [], aliases: false); "
             "data = data.transform_keys { |key| key == true ? 'on' : key }; "
             "puts JSON.generate(data)"],
            input=yaml_text, text=True, capture_output=True,
        )
    except OSError as error:
        raise ValueError(f"Ruby Psych indisponível: {error}") from error
    if result.returncode:
        raise ValueError(result.stderr.strip() or "Ruby Psych rejeitou o YAML mutante")
    return json.loads(result.stdout)


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--self-test", metavar="WORKFLOW")
    parser.add_argument("--check-junit", metavar="DIRECTORY")
    args = parser.parse_args()
    if args.self_test:
        return self_test(args.self_test)
    if args.check_junit:
        try:
            check_junit(args.check_junit)
        except (OSError, ET.ParseError, ValueError) as error:
            print(error, file=sys.stderr)
            return 1
        print("JUnit XML: testes executados confirmados.")
        return 0
    parser.error("informe --self-test WORKFLOW ou --check-junit DIRECTORY")


if __name__ == "__main__":
    sys.exit(main())
