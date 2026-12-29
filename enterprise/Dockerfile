FROM python:3.13-slim
WORKDIR /app
COPY requirements.txt .
RUN pip install --no-cache-dir -r requirements.txt
COPY synapse_enterprise ./synapse_enterprise
COPY web ./web
ENV SYNAPSE_ENTERPRISE_HOST=0.0.0.0
ENV SYNAPSE_ENTERPRISE_PORT=8787
EXPOSE 8787
CMD ["python", "-m", "synapse_enterprise"]
