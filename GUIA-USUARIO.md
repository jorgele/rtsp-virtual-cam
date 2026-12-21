# RTSP Virtual Cam: guía rápida

Con este programa, su cámara de seguridad (cámara IP) aparece como una cámara web en Zoom, Teams,
Google Meet y otras aplicaciones.

**Necesita:** una PC con Windows 11, la cámara IP conectada a la misma red, y la **dirección IP,
el usuario y la contraseña** de la cámara (suelen estar en una etiqueta de la cámara o en la app
del fabricante).

## 1. Instalar

1. Haga doble clic en **RtspVirtualCam-setup.exe**.
2. Si Windows pregunta "¿Quiere permitir que esta aplicación haga cambios en el dispositivo?",
   pulse **Sí**.
3. Pulse **Siguiente** e **Instalar**. Al terminar, deje marcada la opción
   **Abrir la configuración de cámaras** y pulse **Finalizar**.

## 2. Agregar su cámara

1. En la ventana **RTSP Virtual Cam - Configuración**, pulse **Agregar...**
2. Complete:
   - **Nombre en Windows**: como quiere que se llame la cámara (por ejemplo, "Cámara entrada").
   - **Marca**: la de su cámara. Si no aparece, elija **Genérica**.
   - **IP o nombre**: la dirección de la cámara (por ejemplo, 192.168.1.64).
   - **Usuario** y **Contraseña** de la cámara.
   - Deje el resto como está.
3. Pulse **Probar (vista previa)**. Debería ver la imagen de la cámara.
4. Pulse **Guardar**.

## 3. Ajustar la imagen (opcional)

En la ventana de la cámara, pulse **Imagen...**. Se abre la vista previa y cada cambio se ve en
el momento:

- **Recorte**: la vista previa muestra la imagen completa con un recuadro amarillo. Arrastre sus
  esquinas o bordes para ajustarlo, o su centro para moverlo. Con **Mantener la proporción** el
  recuadro conserva la forma de la imagen final y no aparecen bandas negras.
- **Ojo de pez**: hacia la derecha endereza las líneas que se ven curvas en los bordes (súbalo
  hasta que las paredes o los marcos de las puertas queden rectos); hacia la izquierda acentúa el
  efecto. El recorte se aplica después de esta corrección, así que siempre queda recto.
- **Zoom**: acerca la imagen. Por debajo de 100 % aleja y se ven los bordes negros.
- **Brillo**, **Contraste** y **Saturación** (intensidad de los colores).
- **Girar** y **Espejar**: por si la cámara está instalada de costado o al revés.

**Restablecer** vuelve todo a como venía. Pulse **Aceptar** y después **Guardar**.

## 4. Usarla

Abra Zoom, Teams, Meet o la app **Cámara** de Windows y elija la cámara con el nombre que le puso.
Si la aplicación ya estaba abierta, ciérrela y vuelva a abrirla.

## Si algo no funciona

| Qué pasa | Qué hacer |
|---|---|
| Al probar dice "Unauthorized" | El usuario o la contraseña no son correctos. |
| Al probar no se ve nada o dice que no se pudo conectar | Revise la IP y que la PC y la cámara estén en la misma red. |
| Se ve la imagen "Sin señal" en la videollamada | La cámara se desconectó. El programa vuelve a intentarlo solo. |
| La cámara no aparece en las aplicaciones | Abra **RTSP Virtual Cam - Configuración** (menú Inicio) y pulse **Volver a registrar todas**. |

Para desinstalar: **Configuración de Windows → Aplicaciones → RTSP Virtual Cam → Desinstalar**.
