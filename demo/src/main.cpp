#include <tyra>
#include <vector>
#include <cmath>
#include <algorithm>

using namespace Tyra;

struct BoxCollider {
  Vec4 min;
  Vec4 max;
  bool isTarget;
};

class CrossStrikeMasterPro : public Game {
 public:
  CrossStrikeMasterPro(Engine* t_engine) : engine(t_engine) {
    playerPos = Vec4(0.0F, 0.0F, 7.5F);
    playerVel = Vec4(0.0F, 0.0F, 0.0F);
    yaw = -1.5708F;
    pitch = 0.0F;
    isGrounded = false;
    walkTimer = 0.0F;

    maxAmmo = 30;
    ammo = maxAmmo;
    fireCooldown = 0;
    reloadTimer = 0;
    recoilOffsetZ = 0.0F;
    recoilPitch = 0.0F;
    adsLerp = 0.0F;

    worldMesh = nullptr;
    viewModelMesh = nullptr;
  }

  ~CrossStrikeMasterPro() {
    delete worldMesh;
    delete viewModelMesh;
  }

  void init() override {
    stapip.setRenderer(&engine->renderer.core);
    engine->renderer.setClearScreenColor(Color(135.0F, 175.0F, 215.0F));

    renderOptions.frustumCulling = PipelineFrustumCulling_Simple;
    renderOptions.shadingType = TyraShadingGouraud;
    renderOptions.blendingEnabled = false;
    renderOptions.antiAliasingEnabled = false;

    worldMesh = buildArenaMap();
    viewModelMesh = buildHandsAndRifle();
  }

  void loop() override {
    updatePhysicsAndInput();
    updateWeaponAndShooting();
    updateCamera();
    updateViewModel();

    engine->renderer.beginFrame(CameraInfo3D(&camPos, &camLookAt));
    engine->renderer.renderer3D.usePipeline(&stapip);

    stapip.render(worldMesh, renderOptions);

    StaPipOptions viewOptions = renderOptions;
    viewOptions.frustumCulling = PipelineFrustumCulling_None;
    stapip.render(viewModelMesh, viewOptions);

    engine->renderer.endFrame();
  }

 private:
  Engine* engine;
  StaPip stapip;
  StaPipOptions renderOptions;

  Vec4 playerPos;
  Vec4 playerVel;
  Vec4 camPos;
  Vec4 camLookAt;
  float yaw;
  float pitch;
  bool isGrounded;
  float walkTimer;

  int ammo;
  int maxAmmo;
  int fireCooldown;
  int reloadTimer;
  float recoilOffsetZ;
  float recoilPitch;
  float adsLerp;

  StaticMesh* worldMesh;
  StaticMesh* viewModelMesh;
  std::vector<BoxCollider> colliders;

  void updatePhysicsAndInput() {
    const auto& leftStick = engine->pad.getLeftJoyPad();
    const auto& rightStick = engine->pad.getRightJoyPad();

    const float gravity = 0.016F;
    const float jumpForce = 0.28F;
    const float accel = isGrounded ? 0.032F : 0.010F;
    const float friction = isGrounded ? 0.82F : 0.96F;
    const float maxSpeed = (adsLerp > 0.5F) ? 0.09F : 0.16F;
    const float lookSpeed = (adsLerp > 0.5F) ? 0.028F : 0.048F;
    const float deadzone = 0.18F;

    float rx = (static_cast<float>(rightStick.h) - 128.0F) / 128.0F;
    float ry = (static_cast<float>(rightStick.v) - 128.0F) / 128.0F;

    if (std::abs(rx) > deadzone) yaw += rx * lookSpeed;
    if (std::abs(ry) > deadzone) pitch -= ry * lookSpeed;

    recoilPitch *= 0.82F;
    if (pitch > 1.45F) pitch = 1.45F;
    if (pitch < -1.45F) pitch = -1.45F;

    Vec4 forward(std::cos(yaw), 0.0F, std::sin(yaw));
    Vec4 right(-std::sin(yaw), 0.0F, std::cos(yaw));

    float lx = (static_cast<float>(leftStick.h) - 128.0F) / 128.0F;
    float ly = (static_cast<float>(leftStick.v) - 128.0F) / 128.0F;

    bool movingInput = false;
    if (std::abs(ly) > deadzone) {
      playerVel += forward * (-ly * accel);
      movingInput = true;
    }
    if (std::abs(lx) > deadzone) {
      playerVel += right * (lx * accel);
      movingInput = true;
    }

    playerVel.x *= friction;
    playerVel.z *= friction;

    float horizSpeed = std::sqrt(playerVel.x * playerVel.x + playerVel.z * playerVel.z);
    if (horizSpeed > maxSpeed) {
      float ratio = maxSpeed / horizSpeed;
      playerVel.x *= ratio;
      playerVel.z *= ratio;
    }

    if (engine->pad.getClicked().Cross && isGrounded) {
      playerVel.y = jumpForce;
      isGrounded = false;
    }

    playerVel.y -= gravity;
    playerPos += playerVel;
    resolveCollisions(0.45F, 1.85F);

    if (playerPos.x > 9.4F) { playerPos.x = 9.4F; playerVel.x = 0.0F; }
    if (playerPos.x < -9.4F) { playerPos.x = -9.4F; playerVel.x = 0.0F; }
    if (playerPos.z > 9.4F) { playerPos.z = 9.4F; playerVel.z = 0.0F; }
    if (playerPos.z < -9.4F) { playerPos.z = -9.4F; playerVel.z = 0.0F; }

    if (isGrounded && movingInput && horizSpeed > 0.03F) {
      walkTimer += 0.22F;
    } else {
      walkTimer = 0.0F;
    }
  }

  void resolveCollisions(float radius, float height) {
    isGrounded = false;

    if (playerPos.y <= 0.0F) {
      playerPos.y = 0.0F;
      playerVel.y = 0.0F;
      isGrounded = true;
    }

    for (const auto& box : colliders) {
      bool overlapX = (playerPos.x + radius > box.min.x) && (playerPos.x - radius < box.max.x);
      bool overlapZ = (playerPos.z + radius > box.min.z) && (playerPos.z - radius < box.max.z);
      bool overlapY = (playerPos.y + height > box.min.y) && (playerPos.y < box.max.y);

      if (overlapX && overlapZ && overlapY) {
        float penLeft = (playerPos.x + radius) - box.min.x;
        float penRight = box.max.x - (playerPos.x - radius);
        float penFront = (playerPos.z + radius) - box.min.z;
        float penBack = box.max.z - (playerPos.z - radius);
        float penTop = box.max.y - playerPos.y;

        float minPen = std::min({penLeft, penRight, penFront, penBack, penTop});

        if (minPen == penTop && playerVel.y <= 0.0F) {
          playerPos.y = box.max.y;
          playerVel.y = 0.0F;
          isGrounded = true;
        } else if (minPen == penLeft) {
          playerPos.x = box.min.x - radius;
          playerVel.x = 0.0F;
        } else if (minPen == penRight) {
          playerPos.x = box.max.x + radius;
          playerVel.x = 0.0F;
        } else if (minPen == penFront) {
          playerPos.z = box.min.z - radius;
          playerVel.z = 0.0F;
        } else if (minPen == penBack) {
          playerPos.z = box.max.z + radius;
          playerVel.z = 0.0F;
        }
      }
    }
  }

  void updateWeaponAndShooting() {
    if (fireCooldown > 0) fireCooldown--;

    if (engine->pad.getPressed().L1) {
      adsLerp += (1.0F - adsLerp) * 0.25F;
    } else {
      adsLerp += (0.0F - adsLerp) * 0.25F;
    }

    if ((engine->pad.getClicked().R2 && ammo < maxAmmo && reloadTimer == 0) || (ammo == 0 && reloadTimer == 0)) {
      reloadTimer = 75;
    }

    if (reloadTimer > 0) {
      reloadTimer--;
      if (reloadTimer == 0) ammo = maxAmmo;
      return;
    }

    if (engine->pad.getPressed().R1 && fireCooldown == 0 && ammo > 0) {
      ammo--;
      fireCooldown = 6;

      float recoilMult = (adsLerp > 0.5F) ? 0.55F : 1.0F;
      recoilOffsetZ = 0.09F * recoilMult;
      recoilPitch += 0.032F * recoilMult;

      fireRaycast();
    }

    recoilOffsetZ *= 0.75F;
  }

  void fireRaycast() {
    float totalPitch = pitch + recoilPitch;
    Vec4 rayDir(
        std::cos(totalPitch) * std::cos(yaw),
        std::sin(totalPitch),
        std::cos(totalPitch) * std::sin(yaw));

    Vec4 rayPos = camPos;
    const float stepSize = 0.25F;

    for (int i = 0; i < 100; i++) {
      rayPos += rayDir * stepSize;
      if (rayPos.y <= 0.0F) break;

      bool hit = false;
      for (const auto& box : colliders) {
        if (rayPos.x >= box.min.x && rayPos.x <= box.max.x &&
            rayPos.y >= box.min.y && rayPos.y <= box.max.y &&
            rayPos.z >= box.min.z && rayPos.z <= box.max.z) {
          hit = true;
          break;
        }
      }
      if (hit) break;
    }
  }

  void updateCamera() {
    float eyeBob = std::sin(walkTimer) * 0.045F;
    camPos = Vec4(playerPos.x, playerPos.y + 1.65F + eyeBob, playerPos.z);

    float totalPitch = pitch + recoilPitch;
    Vec4 dir(
        std::cos(totalPitch) * std::cos(yaw),
        std::sin(totalPitch),
        std::cos(totalPitch) * std::sin(yaw));

    camLookAt = camPos + dir;
  }

  void updateViewModel() {
    float bobX = std::cos(walkTimer * 0.5F) * 0.015F * (1.0F - adsLerp * 0.7F);
    float bobY = std::abs(std::sin(walkTimer * 0.5F)) * 0.015F * (1.0F - adsLerp * 0.7F);

    float offsetX = (0.24F * (1.0F - adsLerp)) + bobX;
    float offsetY = (-0.22F * (1.0F - adsLerp)) + (-0.145F * adsLerp) - bobY;
    float offsetZ = -0.45F + recoilOffsetZ;
    float reloadTilt = (reloadTimer > 0) ? -0.45F : 0.0F;

    viewModelMesh->translation.identity();
    viewModelMesh->translation.translate(camPos.x, camPos.y, camPos.z);
    viewModelMesh->rotation.identity();
    viewModelMesh->rotation.rotateY(-yaw - 1.5708F);
    viewModelMesh->rotation.rotateX(pitch + recoilPitch + reloadTilt);
    viewModelMesh->translation.translate(offsetX, offsetY, offsetZ);
  }

  StaticMesh* buildArenaMap() {
    MeshBuilderData data;
    colliders.clear();

    const int gridSize = 10;
    const float tileSize = 2.0F;
    const float offset = (gridSize * tileSize) * 0.5F;

    for (int x = 0; x < gridSize; x++) {
      for (int z = 0; z < gridSize; z++) {
        float x0 = (x * tileSize) - offset;
        float z0 = (z * tileSize) - offset;
        float x1 = x0 + tileSize;
        float z1 = z0 + tileSize;

        bool isEven = ((x + z) % 2 == 0);
        Color tileColor = isEven ? Color(150.0F, 145.0F, 135.0F)
                                 : Color(115.0F, 110.0F, 102.0F);

        addBoxToMesh(&data, Vec4(x0 + 0.03F, -0.2F, z0 + 0.03F),
                     Vec4(x1 - 0.03F, 0.0F, z1 - 0.03F), tileColor);
        addBoxToMesh(&data, Vec4(x0, -0.22F, z0),
                     Vec4(x1, -0.02F, z1), Color(45.0F, 45.0F, 48.0F));
      }
    }

    Color wallCol(95.0F, 102.0F, 110.0F);
    addBoxToMesh(&data, Vec4(-10.4F, 0.0F, -10.4F), Vec4(10.4F, 3.2F, -10.0F), wallCol);
    addBoxToMesh(&data, Vec4(-10.4F, 0.0F, 10.0F), Vec4(10.4F, 3.2F, 10.4F), wallCol);
    addBoxToMesh(&data, Vec4(-10.4F, 0.0F, -10.0F), Vec4(-10.0F, 3.2F, 10.0F), wallCol);
    addBoxToMesh(&data, Vec4(10.0F, 0.0F, -10.0F), Vec4(10.4F, 3.2F, 10.0F), wallCol);

#include <tyra>
#include <vector>
#include <cmath>
#include <algorithm>

using namespace Tyra;

struct BoxCollider {
  Vec4 min;
  Vec4 max;
  bool isTarget;
};

class CrossStrikeMasterPro : public Game {
 public:
  CrossStrikeMasterPro(Engine* t_engine) : engine(t_engine) {
    playerPos = Vec4(0.0F, 0.0F, 7.5F);
    playerVel = Vec4(0.0F, 0.0F, 0.0F);
    yaw = -1.5708F;
    pitch = 0.0F;
    isGrounded = false;
    walkTimer = 0.0F;

    maxAmmo = 30;
    ammo = maxAmmo;
    fireCooldown = 0;
    reloadTimer = 0;
    recoilOffsetZ = 0.0F;
    recoilPitch = 0.0F;
    adsLerp = 0.0F;

    worldMesh = nullptr;
    viewModelMesh = nullptr;
  }

  ~CrossStrikeMasterPro() {
    delete worldMesh;
    delete viewModelMesh;
  }

  void init() override {
    stapip.setRenderer(&engine->renderer.core);
    engine->renderer.setClearScreenColor(Color(135.0F, 175.0F, 215.0F));

    renderOptions.frustumCulling = PipelineFrustumCulling_Simple;
    renderOptions.shadingType = TyraShadingGouraud;
    renderOptions.blendingEnabled = false;
    renderOptions.antiAliasingEnabled = false;

    worldMesh = buildArenaMap();
    viewModelMesh = buildHandsAndRifle();
  }

  void loop() override {
    updatePhysicsAndInput();
    updateWeaponAndShooting();
    updateCamera();
    updateViewModel();

    engine->renderer.beginFrame(CameraInfo3D(&camPos, &camLookAt));
    engine->renderer.renderer3D.usePipeline(&stapip);

    stapip.render(worldMesh, renderOptions);

    StaPipOptions viewOptions = renderOptions;
    viewOptions.frustumCulling = PipelineFrustumCulling_None;
    stapip.render(viewModelMesh, viewOptions);

    engine->renderer.endFrame();
  }

 private:
  Engine* engine;
  StaPip stapip;
  StaPipOptions renderOptions;

  Vec4 playerPos;
  Vec4 playerVel;
  Vec4 camPos;
  Vec4 camLookAt;
  float yaw;
  float pitch;
  bool isGrounded;
  float walkTimer;

  int ammo;
  int maxAmmo;
  int fireCooldown;
  int reloadTimer;
  float recoilOffsetZ;
  float recoilPitch;
  float adsLerp;

  StaticMesh* worldMesh;
  StaticMesh* viewModelMesh;
  std::vector<BoxCollider> colliders;

  void updatePhysicsAndInput() {
    const auto& leftStick = engine->pad.getLeftJoyPad();
    const auto& rightStick = engine->pad.getRightJoyPad();

    const float gravity = 0.016F;
    const float jumpForce = 0.28F;
    const float accel = isGrounded ? 0.032F : 0.010F;
    const float friction = isGrounded ? 0.82F : 0.96F;
    const float maxSpeed = (adsLerp > 0.5F) ? 0.09F : 0.16F;
    const float lookSpeed = (adsLerp > 0.5F) ? 0.028F : 0.048F;
    const float deadzone = 0.18F;

    float rx = (static_cast<float>(rightStick.h) - 128.0F) / 128.0F;
    float ry = (static_cast<float>(rightStick.v) - 128.0F) / 128.0F;

    if (std::abs(rx) > deadzone) yaw += rx * lookSpeed;
    if (std::abs(ry) > deadzone) pitch -= ry * lookSpeed;

    recoilPitch *= 0.82F;
    if (pitch > 1.45F) pitch = 1.45F;
    if (pitch < -1.45F) pitch = -1.45F;

    Vec4 forward(std::cos(yaw), 0.0F, std::sin(yaw));
    Vec4 right(-std::sin(yaw), 0.0F, std::cos(yaw));

    float lx = (static_cast<float>(leftStick.h) - 128.0F) / 128.0F;
    float ly = (static_cast<float>(leftStick.v) - 128.0F) / 128.0F;

    bool movingInput = false;
    if (std::abs(ly) > deadzone) {
      playerVel += forward * (-ly * accel);
      movingInput = true;
    }
    if (std::abs(lx) > deadzone) {
      playerVel += right * (lx * accel);
      movingInput = true;
    }

    playerVel.x *= friction;
    playerVel.z *= friction;

    float horizSpeed = std::sqrt(playerVel.x * playerVel.x + playerVel.z * playerVel.z);
    if (horizSpeed > maxSpeed) {
      float ratio = maxSpeed / horizSpeed;
      playerVel.x *= ratio;
      playerVel.z *= ratio;
    }

    if (engine->pad.getClicked().Cross && isGrounded) {
      playerVel.y = jumpForce;
      isGrounded = false;
    }

    playerVel.y -= gravity;
    playerPos += playerVel;
    resolveCollisions(0.45F, 1.85F);

    if (playerPos.x > 9.4F) { playerPos.x = 9.4F; playerVel.x = 0.0F; }
    if (playerPos.x < -9.4F) { playerPos.x = -9.4F; playerVel.x = 0.0F; }
    if (playerPos.z > 9.4F) { playerPos.z = 9.4F; playerVel.z = 0.0F; }
    if (playerPos.z < -9.4F) { playerPos.z = -9.4F; playerVel.z = 0.0F; }

    if (isGrounded && movingInput && horizSpeed > 0.03F) {
      walkTimer += 0.22F;
    } else {
      walkTimer = 0.0F;
    }
  }

  void resolveCollisions(float radius, float height) {
    isGrounded = false;

    if (playerPos.y <= 0.0F) {
      playerPos.y = 0.0F;
      playerVel.y = 0.0F;
      isGrounded = true;
    }

    for (const auto& box : colliders) {
      bool overlapX = (playerPos.x + radius > box.min.x) && (playerPos.x - radius < box.max.x);
      bool overlapZ = (playerPos.z + radius > box.min.z) && (playerPos.z - radius < box.max.z);
      bool overlapY = (playerPos.y + height > box.min.y) && (playerPos.y < box.max.y);

      if (overlapX && overlapZ && overlapY) {
        float penLeft = (playerPos.x + radius) - box.min.x;
        float penRight = box.max.x - (playerPos.x - radius);
        float penFront = (playerPos.z + radius) - box.min.z;
        float penBack = box.max.z - (playerPos.z - radius);
        float penTop = box.max.y - playerPos.y;

        float minPen = std::min({penLeft, penRight, penFront, penBack, penTop});

        if (minPen == penTop && playerVel.y <= 0.0F) {
          playerPos.y = box.max.y;
          playerVel.y = 0.0F;
          isGrounded = true;
        } else if (minPen == penLeft) {
          playerPos.x = box.min.x - radius;
          playerVel.x = 0.0F;
        } else if (minPen == penRight) {
          playerPos.x = box.max.x + radius;
          playerVel.x = 0.0F;
        } else if (minPen == penFront) {
          playerPos.z = box.min.z - radius;
          playerVel.z = 0.0F;
        } else if (minPen == penBack) {
          playerPos.z = box.max.z + radius;
          playerVel.z = 0.0F;
        }
      }
    }
  }

  void updateWeaponAndShooting() {
    if (fireCooldown > 0) fireCooldown--;

    if (engine->pad.getPressed().L1) {
      adsLerp += (1.0F - adsLerp) * 0.25F;
    } else {
      adsLerp += (0.0F - adsLerp) * 0.25F;
    }

    if ((engine->pad.getClicked().R2 && ammo < maxAmmo && reloadTimer == 0) || (ammo == 0 && reloadTimer == 0)) {
      reloadTimer = 75;
    }

    if (reloadTimer > 0) {
      reloadTimer--;
      if (reloadTimer == 0) ammo = maxAmmo;
      return;
    }

    if (engine->pad.getPressed().R1 && fireCooldown == 0 && ammo > 0) {
      ammo--;
      fireCooldown = 6;

      float recoilMult = (adsLerp > 0.5F) ? 0.55F : 1.0F;
      recoilOffsetZ = 0.09F * recoilMult;
      recoilPitch += 0.032F * recoilMult;

      fireRaycast();
    }

    recoilOffsetZ *= 0.75F;
  }

  void fireRaycast() {
    float totalPitch = pitch + recoilPitch;
    Vec4 rayDir(
        std::cos(totalPitch) * std::cos(yaw),
        std::sin(totalPitch),
        std::cos(totalPitch) * std::sin(yaw));

    Vec4 rayPos = camPos;
    const float stepSize = 0.25F;

    for (int i = 0; i < 100; i++) {
      rayPos += rayDir * stepSize;
      if (rayPos.y <= 0.0F) break;

      bool hit = false;
      for (const auto& box : colliders) {
        if (rayPos.x >= box.min.x && rayPos.x <= box.max.x &&
            rayPos.y >= box.min.y && rayPos.y <= box.max.y &&
            rayPos.z >= box.min.z && rayPos.z <= box.max.z) {
          hit = true;
          break;
        }
      }
      if (hit) break;
    }
  }

  void updateCamera() {
    float eyeBob = std::sin(walkTimer) * 0.045F;
    camPos = Vec4(playerPos.x, playerPos.y + 1.65F + eyeBob, playerPos.z);

    float totalPitch = pitch + recoilPitch;
    Vec4 dir(
        std::cos(totalPitch) * std::cos(yaw),
        std::sin(totalPitch),
        std::cos(totalPitch) * std::sin(yaw));

    camLookAt = camPos + dir;
  }

  void updateViewModel() {
    float bobX = std::cos(walkTimer * 0.5F) * 0.015F * (1.0F - adsLerp * 0.7F);
    float bobY = std::abs(std::sin(walkTimer * 0.5F)) * 0.015F * (1.0F - adsLerp * 0.7F);

    float offsetX = (0.24F * (1.0F - adsLerp)) + bobX;
    float offsetY = (-0.22F * (1.0F - adsLerp)) + (-0.145F * adsLerp) - bobY;
    float offsetZ = -0.45F + recoilOffsetZ;
    float reloadTilt = (reloadTimer > 0) ? -0.45F : 0.0F;

    viewModelMesh->translation.identity();
    viewModelMesh->translation.translate(camPos.x, camPos.y, camPos.z);
    viewModelMesh->rotation.identity();
    viewModelMesh->rotation.rotateY(-yaw - 1.5708F);
    viewModelMesh->rotation.rotateX(pitch + recoilPitch + reloadTilt);
    viewModelMesh->translation.translate(offsetX, offsetY, offsetZ);
  }

  StaticMesh* buildArenaMap() {
    MeshBuilderData data;
    colliders.clear();

    const int gridSize = 10;
    const float tileSize = 2.0F;
    const float offset = (gridSize * tileSize) * 0.5F;

    for (int x = 0; x < gridSize; x++) {
      for (int z = 0; z < gridSize; z++) {
        float x0 = (x * tileSize) - offset;
        float z0 = (z * tileSize) - offset;
        float x1 = x0 + tileSize;
        float z1 = z0 + tileSize;

        bool isEven = ((x + z) % 2 == 0);
        Color tileColor = isEven ? Color(150.0F, 145.0F, 135.0F)
                                 : Color(115.0F, 110.0F, 102.0F);

        addBoxToMesh(&data, Vec4(x0 + 0.03F, -0.2F, z0 + 0.03F),
                     Vec4(x1 - 0.03F, 0.0F, z1 - 0.03F), tileColor);
        addBoxToMesh(&data, Vec4(x0, -0.22F, z0),
                     Vec4(x1, -0.02F, z1), Color(45.0F, 45.0F, 48.0F));
      }
    }

    Color wallCol(95.0F, 102.0F, 110.0F);
    addBoxToMesh(&data, Vec4(-10.4F, 0.0F, -10.4F), Vec4(10.4F, 3.2F, -10.0F), wallCol);
    addBoxToMesh(&data, Vec4(-10.4F, 0.0F, 10.0F), Vec4(10.4F, 3.2F, 10.4F), wallCol);
    addBoxToMesh(&data, Vec4(-10.4F, 0.0F, -10.0F), Vec4(-10.0F, 3.2F, 10.0F), wallCol);
    addBoxToMesh(&data, Vec4(10.0F, 0.0F, -10.0F), Vec4(10.4F, 3.2F, 10.0F), wallCol);

