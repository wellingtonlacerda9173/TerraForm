"""Avalia a distribuição de partições do Azure Cosmos DB via Azure Monitor."""
import argparse
import json
import shutil
import subprocess
import sys
from datetime import datetime, timedelta, timezone


def metric(resource, name, aggregation, dimension_filter, start, end):
    az = shutil.which("az")
    if not az:
        raise RuntimeError("Azure CLI (az) não encontrado no PATH.")
    command = [az, "monitor", "metrics", "list", "--resource", resource,
               "--metric", name, "--aggregation", aggregation,
               "--interval", "PT5M", "--start-time", start, "--end-time", end,
               "--filter", dimension_filter, "--output", "json"]
    result = subprocess.run(command, capture_output=True, text=True, encoding="utf-8")
    if result.returncode:
        raise RuntimeError(result.stderr.strip() or "Falha ao consultar Azure Monitor.")
    data = json.loads(result.stdout)
    values = data.get("value", [])
    if not values or values[0].get("errorCode") not in (None, "Success"):
        raise RuntimeError(f"Métrica indisponível: {name}")
    return values[0].get("timeseries", [])


def latest(series, field):
    points = [p for p in series.get("data", []) if p.get(field) is not None]
    return max(points, key=lambda p: p["timeStamp"]) if points else None


def by_partition(series_list):
    result = {}
    for series in series_list:
        dimensions = {m["name"]["value"].lower(): m["value"]
                      for m in series.get("metadatavalues", [])}
        partition = dimensions.get("physicalpartitionid")
        point = latest(series, "maximum")
        if partition is not None and point:
            result[partition] = point
    return result


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--resource-id", required=True, help="ID ARM da conta Cosmos DB")
    parser.add_argument("--database", required=True)
    parser.add_argument("--container", required=True)
    parser.add_argument("--region", required=True, help="Valor da dimensão Region no Azure Monitor")
    args = parser.parse_args()
    for value in (args.database, args.container, args.region):
        if "'" in value:
            parser.error("Os nomes não podem conter aspas simples neste script.")
    base = (f"DatabaseName eq '{args.database}' and CollectionName eq '{args.container}'"
            f" and Region eq '{args.region}'")
    split = base + " and PhysicalPartitionId eq '*'"
    now = datetime.now(timezone.utc)
    start = (now - timedelta(minutes=30)).strftime("%Y-%m-%dT%H:%M:%SZ")
    end = now.strftime("%Y-%m-%dT%H:%M:%SZ")
    def query(name, filt):
        return metric(args.resource_id, name, "Maximum", filt, start, end)

    count_points = [latest(s, "maximum") for s in query("PhysicalPartitionCount", base)]
    count_points = [p for p in count_points if p]
    if not count_points:
        raise RuntimeError("Sem contagem de partições no período. Verifique região e métricas.")
    count = int(max(count_points, key=lambda p: p["timeStamp"])["maximum"])
    if count <= 0:
        raise RuntimeError("Contagem de partições inválida.")
    throughput = by_partition(query("PhysicalPartitionThroughputInfo", split))
    sizes = by_partition(query("PhysicalPartitionSizeInfo", split))
    if len(throughput) != count or len(sizes) != count:
        raise RuntimeError("Métricas por partição incompletas ou throughput indisponível; "
                           "não é possível avaliar a consolidação com segurança.")
    if set(throughput) != set(sizes):
        raise RuntimeError("Os IDs das partições diferem entre as métricas.")
    avg_gib = sum(p["maximum"] for p in sizes.values()) / count / (1024 ** 3)
    print(f"Banco: {args.database} | Container: {args.container} | Região: {args.region}")
    print(f"Partições físicas: {count} | Tamanho médio por partição: {avg_gib:.2f} GiB")
    print("Partição | RU/s provisionadas | Tamanho GiB")
    for partition in sorted(throughput):
        print(f"{partition} | {throughput[partition]['maximum']:.0f} | "
              f"{sizes[partition]['maximum'] / (1024 ** 3):.2f}")
    low_ru = all(p["maximum"] <= 5000 for p in throughput.values())
    # A documentação usa GB. O limite abaixo usa GB decimais.
    avg_gb = sum(p["maximum"] for p in sizes.values()) / count / 1_000_000_000
    candidate = count > 1 and low_ru and avg_gb < 20
    print(f"Média em GB: {avg_gb:.2f}")
    print("Possível candidato à consolidação: " + ("SIM" if candidate else "NÃO"))
    print("Critério indicativo: mais de uma partição, até 5.000 RU/s por partição e média < 20 GB.")
    print("Valores máximos por intervalo de 5 min, usando a amostra mais recente disponível em 30 min.")


if __name__ == "__main__":
    try:
        main()
    except (RuntimeError, ValueError, OSError) as exc:
        print(f"Erro: {exc}", file=sys.stderr)
        sys.exit(1)
