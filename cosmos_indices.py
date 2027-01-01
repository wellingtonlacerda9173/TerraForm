"""Relatório de uso de índices do Azure Cosmos DB (API for NoSQL)."""
import argparse
import base64
import json
import os
import sys
from datetime import datetime, timedelta, timezone

from cosmos_particoes import latest, metric


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--resource-id', required=True, help='ID ARM da conta')
    parser.add_argument('--database', required=True)
    parser.add_argument('--container', required=True)
    parser.add_argument('--region', required=True, help='Dimensão Region do Azure Monitor')
    parser.add_argument('--query-file', help='Arquivo SQL UTF-8 opcional para medir uma consulta real')
    args = parser.parse_args()
    if any("'" in v for v in (args.database, args.container, args.region)):
        parser.error('Os nomes não podem conter aspas simples neste script.')
    filt = (f"DatabaseName eq '{args.database}' and CollectionName eq '{args.container}'"
            f" and Region eq '{args.region}'")
    end = datetime.now(timezone.utc)
    start = (end - timedelta(minutes=30)).strftime('%Y-%m-%dT%H:%M:%SZ')
    end = end.strftime('%Y-%m-%dT%H:%M:%SZ')

    def read_usage(name):
        series = metric(args.resource_id, name, 'Maximum', filt, start, end)
        points = [p for s in series if (p := latest(s, 'maximum'))]
        if len(points) != 1:
            raise RuntimeError(f'{name}: esperado um único valor para banco, container e região; '
                               'verifique a disponibilidade das métricas.')
        return points[0]

    data = read_usage('DataUsageV2')
    index = read_usage('IndexUsageV2')
    data_bytes, index_bytes = data['maximum'], index['maximum']
    print(f'Banco: {args.database} | Container: {args.container} | Região: {args.region}')
    print(f'Dados: {data_bytes / 1024**3:.3f} GiB ({data["timeStamp"]})')
    print(f'Índices: {index_bytes / 1024**3:.3f} GiB ({index["timeStamp"]})')
    if data_bytes > 0:
        print(f'Relação índices/dados: {100 * index_bytes / data_bytes:.2f}%')
    else:
        print('Relação índices/dados: indisponível (dados zerados).')
    print('Esta relação mede espaço ocupado, não fragmentação.')

    if args.query_file:
        from azure.cosmos import CosmosClient
        endpoint = os.environ.get('COSMOS_ENDPOINT')
        key = os.environ.get('COSMOS_KEY')
        if not endpoint or not key:
            raise RuntimeError('Defina COSMOS_ENDPOINT e COSMOS_KEY para medir a consulta.')
        with open(args.query_file, encoding='utf-8-sig') as file:
            query = file.read()

        def report(headers, _body):
            headers = {k.lower(): v for k, v in headers.items()}
            print('RU da resposta:', headers.get('x-ms-request-charge', 'indisponível'))
            print('Métricas da consulta:', headers.get('x-ms-documentdb-query-metrics', 'indisponível'))
            encoded = headers.get('x-ms-cosmos-index-utilization')
            if encoded:
                try:
                    decoded = base64.b64decode(encoded).decode('utf-8')
                    print('Índices utilizados e potenciais:', decoded)
                except (ValueError, UnicodeError):
                    print('Métrica de índice:', encoded)

        with CosmosClient(endpoint, credential=key) as client:
            container = client.get_database_client(args.database).get_container_client(args.container)
            results = container.query_items(query=query, enable_cross_partition_query=True,
                                           populate_query_metrics=True, populate_index_metrics=True,
                                           response_hook=report)
            count = sum(1 for _ in results)
            print('Resultados lidos:', count)


if __name__ == '__main__':
    try:
        main()
    except (RuntimeError, OSError, ValueError, ImportError) as exc:
        print(f'Erro: {exc}', file=sys.stderr)
        sys.exit(1)
