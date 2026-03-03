-- V8: карточка техпроцесса и версии техпроцесса.
-- Взаимодействие:
-- - Требует public.details_catalog из V5 (пара detail_id + detail_global_id FK).
-- - Использует public.global_object_registry из V3 (global_id + sync-триггер).
-- - Связывает tech_process_catalog.version_of_process -> tech_process_versions.id.
-- - Файлы версий выносятся в следующую миграцию V9.
CREATE TABLE IF NOT EXISTS public.tech_process_catalog (
    -- id: первичный ключ техпроцесса
    id BIGSERIAL PRIMARY KEY,
    -- global_id: глобальный идентификатор записи из реестра
    global_id BIGINT NOT NULL,

    -- detail_id: ссылка на деталь
    detail_id BIGINT NOT NULL,
    -- detail_global_id: глобальный идентификатор детали из details_catalog
    detail_global_id BIGINT NOT NULL,

    -- карточка техпроцесса
    process_code TEXT NOT NULL,
    name TEXT NOT NULL,
    process_kind TEXT NOT NULL DEFAULT 'main',
    status TEXT NOT NULL DEFAULT 'черновик',
    notes TEXT NULL,

    -- ссылка на текущую версию (FK добавляется после создания таблицы версий)
    version_of_process BIGINT NULL,

    -- soft delete
    is_deleted BOOLEAN NOT NULL DEFAULT false,
    deleted_at TIMESTAMPTZ NULL,

    -- временные метки
    created_at TIMESTAMPTZ NOT NULL DEFAULT now(),
    updated_at TIMESTAMPTZ NOT NULL DEFAULT now(),

    CONSTRAINT tech_process_catalog_global_id_uniq UNIQUE (global_id),
    CONSTRAINT tech_process_catalog_detail_pair_fk
      FOREIGN KEY (detail_id, detail_global_id)
      REFERENCES public.details_catalog(id, global_id)
      ON DELETE RESTRICT
      ON UPDATE CASCADE,
    CONSTRAINT tech_process_catalog_detail_code_uniq UNIQUE (detail_id, process_code),
    CONSTRAINT tech_process_catalog_global_id_fk
      FOREIGN KEY (global_id)
      REFERENCES public.global_object_registry(global_id)
);

CREATE INDEX IF NOT EXISTS idx_tech_process_catalog_detail_id
    ON public.tech_process_catalog (detail_id);

CREATE INDEX IF NOT EXISTS idx_tech_process_catalog_detail_pair
    ON public.tech_process_catalog (detail_id, detail_global_id);

CREATE INDEX IF NOT EXISTS idx_tech_process_catalog_status
    ON public.tech_process_catalog (status);

CREATE INDEX IF NOT EXISTS idx_tech_process_catalog_soft_delete
    ON public.tech_process_catalog (is_deleted, deleted_at);

-- Trigger function: sync_tech_process_catalog_to_registry
-- Что делает:
-- - BEFORE INSERT: гарантирует наличие записи в global_object_registry для
--   object_type='tech_process' и записывает полученный global_id в NEW.global_id.
-- - AFTER DELETE: удаляет запись из global_object_registry для удаляемого техпроцесса.
-- Зачем нужен:
-- - Поддерживает согласованность между карточкой техпроцесса и глобальным реестром объектов.
CREATE OR REPLACE FUNCTION public.sync_tech_process_catalog_to_registry()
RETURNS TRIGGER
LANGUAGE plpgsql
AS $$
BEGIN
  IF (TG_OP = 'INSERT') THEN
    IF (NEW.id IS NULL) THEN
      NEW.id := nextval('public.tech_process_catalog_id_seq');
    END IF;

    IF (NEW.global_id IS NULL) THEN
      INSERT INTO public.global_object_registry (object_type, object_id)
      VALUES ('tech_process', NEW.id)
      RETURNING global_id INTO NEW.global_id;
    ELSE
      INSERT INTO public.global_object_registry (global_id, object_type, object_id)
      VALUES (NEW.global_id, 'tech_process', NEW.id)
      RETURNING global_id INTO NEW.global_id;
    END IF;

    RETURN NEW;
  END IF;

  IF (TG_OP = 'DELETE') THEN
    DELETE FROM public.global_object_registry
     WHERE object_type = 'tech_process'
       AND object_id = OLD.id;
    RETURN OLD;
  END IF;

  RETURN NULL;
END;
$$;

DROP TRIGGER IF EXISTS trg_sync_tech_process_catalog_to_registry ON public.tech_process_catalog;
DROP TRIGGER IF EXISTS trg_sync_tech_process_catalog_to_registry_insert ON public.tech_process_catalog;
DROP TRIGGER IF EXISTS trg_sync_tech_process_catalog_to_registry_delete ON public.tech_process_catalog;

-- Триггеры: BEFORE INSERT и AFTER DELETE (два триггера для обхода FK при удалении из registry).
CREATE TRIGGER trg_sync_tech_process_catalog_to_registry_insert
BEFORE INSERT ON public.tech_process_catalog
FOR EACH ROW
EXECUTE FUNCTION public.sync_tech_process_catalog_to_registry();

CREATE TRIGGER trg_sync_tech_process_catalog_to_registry_delete
AFTER DELETE ON public.tech_process_catalog
FOR EACH ROW
EXECUTE FUNCTION public.sync_tech_process_catalog_to_registry();

-- Trigger function: sync_tech_process_catalog_detail_global_id
-- Что делает:
-- - BEFORE INSERT/UPDATE синхронизирует пару detail_id + detail_global_id с details_catalog.
-- - Если передано только одно поле (detail_id или detail_global_id), второе подставляется автоматически.
-- - Если переданы оба и они не соответствуют одной записи details_catalog, выбрасывает ошибку.
CREATE OR REPLACE FUNCTION public.sync_tech_process_catalog_detail_global_id()
RETURNS TRIGGER
LANGUAGE plpgsql
AS $$
DECLARE
  v_detail_id BIGINT;
  v_detail_global_id BIGINT;
BEGIN
  IF NEW.detail_id IS NULL AND NEW.detail_global_id IS NULL THEN
    RAISE EXCEPTION 'both detail_id and detail_global_id are NULL';
  END IF;

  IF NEW.detail_id IS NOT NULL THEN
    SELECT d.id, d.global_id
      INTO v_detail_id, v_detail_global_id
      FROM public.details_catalog d
     WHERE d.id = NEW.detail_id;
  ELSE
    SELECT d.id, d.global_id
      INTO v_detail_id, v_detail_global_id
      FROM public.details_catalog d
     WHERE d.global_id = NEW.detail_global_id;
  END IF;

  IF v_detail_id IS NULL THEN
    IF NEW.detail_id IS NULL THEN
      RAISE EXCEPTION 'detail_global_id % not found in details_catalog', NEW.detail_global_id;
    ELSE
      RAISE EXCEPTION 'detail_id % not found in details_catalog', NEW.detail_id;
    END IF;
  END IF;

  IF NEW.detail_id IS NULL THEN
    NEW.detail_id := v_detail_id;
  ELSIF NEW.detail_id <> v_detail_id THEN
    RAISE EXCEPTION
      'detail_id % does not match details_catalog.id % for detail_global_id %',
      NEW.detail_id, v_detail_id, NEW.detail_global_id;
  END IF;

  IF NEW.detail_global_id IS NULL THEN
    NEW.detail_global_id := v_detail_global_id;
  ELSIF NEW.detail_global_id <> v_detail_global_id THEN
    RAISE EXCEPTION
      'detail_global_id % does not match details_catalog.global_id % for detail_id %',
      NEW.detail_global_id, v_detail_global_id, NEW.detail_id;
  END IF;

  RETURN NEW;
END;
$$;

DROP TRIGGER IF EXISTS trg_sync_tech_process_catalog_detail_global_id ON public.tech_process_catalog;

CREATE TRIGGER trg_sync_tech_process_catalog_detail_global_id
BEFORE INSERT OR UPDATE OF detail_id, detail_global_id ON public.tech_process_catalog
FOR EACH ROW
EXECUTE FUNCTION public.sync_tech_process_catalog_detail_global_id();

-- Trigger function: sync_tech_process_count
-- Что делает:
-- - AFTER INSERT:
--   пересчитывает и записывает актуальное количество НЕ удаленных (is_deleted=false)
--   техпроцессов для NEW.detail_id в details_catalog.tech_process_count.
-- - AFTER UPDATE:
--   если техпроцесс перенесли на другую деталь (detail_id изменился), пересчитывает
--   счетчик и для OLD.detail_id, и для NEW.detail_id.
--   В остальных случаях пересчитывает счетчик для NEW.detail_id
--   (включая смену is_deleted/status).
-- - AFTER DELETE:
--   пересчитывает счетчик для OLD.detail_id.
-- Зачем нужен:
-- - Поддерживает кэш-поле tech_process_count без ручной логики на уровне приложения.
CREATE OR REPLACE FUNCTION public.sync_tech_process_count()
RETURNS TRIGGER
LANGUAGE plpgsql
AS $$
BEGIN
  IF (TG_OP = 'INSERT') THEN
    UPDATE public.details_catalog d
       SET tech_process_count = (
         SELECT COUNT(*)::BIGINT
           FROM public.tech_process_catalog x
          WHERE x.detail_id = NEW.detail_id
            AND x.is_deleted = false
       )
     WHERE d.id = NEW.detail_id;
    RETURN NEW;
  END IF;

  IF (TG_OP = 'UPDATE') THEN
    IF (NEW.detail_id <> OLD.detail_id) THEN
      UPDATE public.details_catalog d
         SET tech_process_count = (
           SELECT COUNT(*)::BIGINT
             FROM public.tech_process_catalog x
            WHERE x.detail_id = OLD.detail_id
              AND x.is_deleted = false
         )
       WHERE d.id = OLD.detail_id;
    END IF;

    UPDATE public.details_catalog d
       SET tech_process_count = (
         SELECT COUNT(*)::BIGINT
           FROM public.tech_process_catalog x
          WHERE x.detail_id = NEW.detail_id
            AND x.is_deleted = false
       )
     WHERE d.id = NEW.detail_id;

    RETURN NEW;
  END IF;

  IF (TG_OP = 'DELETE') THEN
    UPDATE public.details_catalog d
       SET tech_process_count = (
         SELECT COUNT(*)::BIGINT
           FROM public.tech_process_catalog x
          WHERE x.detail_id = OLD.detail_id
            AND x.is_deleted = false
       )
     WHERE d.id = OLD.detail_id;
    RETURN OLD;
  END IF;

  RETURN NULL;
END;
$$;

DROP TRIGGER IF EXISTS trg_sync_tech_process_count ON public.tech_process_catalog;

-- Trigger: trg_sync_tech_process_count
-- Точка срабатывания: AFTER INSERT OR UPDATE OR DELETE ON public.tech_process_catalog
-- Назначение:
-- - После любого изменения в tech_process_catalog синхронизирует кэш-счетчик
--   details_catalog.tech_process_count (все не удаленные техпроцессы).
CREATE TRIGGER trg_sync_tech_process_count
AFTER INSERT OR UPDATE OR DELETE ON public.tech_process_catalog
FOR EACH ROW
EXECUTE FUNCTION public.sync_tech_process_count();

CREATE TABLE IF NOT EXISTS public.tech_process_versions (
    -- id: первичный ключ версии
    id BIGSERIAL PRIMARY KEY,

    -- techc_process_id: глобальный идентификатор карточки техпроцесса
    techc_process_id BIGINT NOT NULL REFERENCES public.tech_process_catalog(global_id) ON DELETE RESTRICT,

    -- версия/ревизия и статус
    versionname_num INTEGER NOT NULL,
    revision TEXT NOT NULL,
    status TEXT NOT NULL DEFAULT 'черновик',

    -- пояснения по изменению
    change_reason TEXT NULL,
    change_summary TEXT NULL,

    -- период действия
    effective_from TIMESTAMPTZ NULL,
    effective_to TIMESTAMPTZ NULL,

    -- служебные поля
    approved_by TEXT NULL,
    approved_at TIMESTAMPTZ NULL,
    notes TEXT NULL,
    -- кэш-количество файлов версии (все записи из tech_process_files для version_id)
    file_version_quantity BIGINT NOT NULL DEFAULT 0,

    -- soft delete
    is_deleted BOOLEAN NOT NULL DEFAULT false,
    deleted_at TIMESTAMPTZ NULL,

    -- временные метки
    created_at TIMESTAMPTZ NOT NULL DEFAULT now(),
    updated_at TIMESTAMPTZ NOT NULL DEFAULT now(),

    CONSTRAINT tech_process_versions_process_version_uniq UNIQUE (techc_process_id, versionname_num),
    CONSTRAINT tech_process_versions_version_positive_chk CHECK (versionname_num > 0),
    CONSTRAINT tech_process_versions_dates_chk
      CHECK (effective_to IS NULL OR effective_from IS NULL OR effective_to > effective_from)
);

CREATE INDEX IF NOT EXISTS idx_tech_process_versions_process_id
    ON public.tech_process_versions (techc_process_id);

CREATE INDEX IF NOT EXISTS idx_tech_process_versions_process_status
    ON public.tech_process_versions (techc_process_id, status);

CREATE INDEX IF NOT EXISTS idx_tech_process_versions_soft_delete
    ON public.tech_process_versions (is_deleted, deleted_at);

-- Trigger function: sync_tech_process_versions_to_registry
-- Что делает:
-- - BEFORE INSERT: гарантирует наличие записи в global_object_registry для
--   object_type='tech_process_version' и object_id=NEW.id.
-- - AFTER DELETE: удаляет запись из global_object_registry для удаляемой версии.
-- Зачем нужен:
-- - Поддерживает global_id-резолвинг для TableDataService/GlobalIdService.
CREATE OR REPLACE FUNCTION public.sync_tech_process_versions_to_registry()
RETURNS TRIGGER
LANGUAGE plpgsql
AS $$
BEGIN
  IF (TG_OP = 'INSERT') THEN
    IF (NEW.id IS NULL) THEN
      NEW.id := nextval('public.tech_process_versions_id_seq');
    END IF;

    INSERT INTO public.global_object_registry (object_type, object_id)
    VALUES ('tech_process_version', NEW.id)
    ON CONFLICT (object_type, object_id) DO NOTHING;

    RETURN NEW;
  END IF;

  IF (TG_OP = 'DELETE') THEN
    DELETE FROM public.global_object_registry
     WHERE object_type = 'tech_process_version'
       AND object_id = OLD.id;
    RETURN OLD;
  END IF;

  RETURN NULL;
END;
$$;

DROP TRIGGER IF EXISTS trg_sync_tech_process_versions_to_registry ON public.tech_process_versions;
DROP TRIGGER IF EXISTS trg_sync_tech_process_versions_to_registry_insert ON public.tech_process_versions;
DROP TRIGGER IF EXISTS trg_sync_tech_process_versions_to_registry_delete ON public.tech_process_versions;

-- Триггеры: BEFORE INSERT и AFTER DELETE.
CREATE TRIGGER trg_sync_tech_process_versions_to_registry_insert
BEFORE INSERT ON public.tech_process_versions
FOR EACH ROW
EXECUTE FUNCTION public.sync_tech_process_versions_to_registry();

CREATE TRIGGER trg_sync_tech_process_versions_to_registry_delete
AFTER DELETE ON public.tech_process_versions
FOR EACH ROW
EXECUTE FUNCTION public.sync_tech_process_versions_to_registry();

ALTER TABLE public.tech_process_catalog
  ADD CONSTRAINT tech_process_catalog_current_version_fk
  FOREIGN KEY (version_of_process)
  REFERENCES public.tech_process_versions(id)
  ON DELETE SET NULL;

CREATE INDEX IF NOT EXISTS idx_tech_process_catalog_current_version_id
    ON public.tech_process_catalog (version_of_process);

-- Trigger function: validate_tech_process_current_version
-- Что делает:
-- - BEFORE INSERT/UPDATE проверяет, что version_of_process (если задан)
--   принадлежит тому же tech_process_catalog.global_id.
-- Зачем нужен:
-- - Запрещает некорректную ссылку на "чужую" версию техпроцесса.
CREATE OR REPLACE FUNCTION public.validate_tech_process_current_version()
RETURNS TRIGGER
LANGUAGE plpgsql
AS $$
BEGIN
  IF (NEW.version_of_process IS NULL) THEN
    RETURN NEW;
  END IF;

  IF NOT EXISTS (
    SELECT 1
      FROM public.tech_process_versions v
     WHERE v.id = NEW.version_of_process
       AND v.techc_process_id = NEW.global_id
  ) THEN
    RAISE EXCEPTION
      'version_of_process % does not belong to tech_process_catalog.global_id %',
      NEW.version_of_process, NEW.global_id;
  END IF;

  RETURN NEW;
END;
$$;

DROP TRIGGER IF EXISTS trg_validate_tech_process_current_version ON public.tech_process_catalog;

CREATE TRIGGER trg_validate_tech_process_current_version
BEFORE INSERT OR UPDATE OF version_of_process ON public.tech_process_catalog
FOR EACH ROW
EXECUTE FUNCTION public.validate_tech_process_current_version();

-- Trigger function: prevent_restore_when_parent_deleted_tech_process_catalog
-- Что делает:
-- - BEFORE UPDATE OF is_deleted, deleted_at на tech_process_catalog
--   запрещает restore (is_deleted=false), если родитель details_catalog помечен is_deleted=true.
CREATE OR REPLACE FUNCTION public.prevent_restore_when_parent_deleted_tech_process_catalog()
RETURNS TRIGGER
LANGUAGE plpgsql
AS $$
BEGIN
  IF NEW.is_deleted = false AND (OLD.is_deleted = true OR OLD.deleted_at IS NOT NULL) THEN
    IF EXISTS (
      SELECT 1 FROM public.details_catalog d
      WHERE d.id = NEW.detail_id AND d.is_deleted = true
    ) THEN
      RAISE EXCEPTION 'Cannot restore tech_process_catalog: parent details_catalog(id=%) is soft-deleted. Restore parent first.', NEW.detail_id;
    END IF;
  END IF;
  RETURN NEW;
END;
$$;

DROP TRIGGER IF EXISTS trg_prevent_restore_when_parent_deleted_tech_process_catalog ON public.tech_process_catalog;

CREATE TRIGGER trg_prevent_restore_when_parent_deleted_tech_process_catalog
BEFORE UPDATE OF is_deleted, deleted_at ON public.tech_process_catalog
FOR EACH ROW
EXECUTE FUNCTION public.prevent_restore_when_parent_deleted_tech_process_catalog();

-- Trigger function: prevent_restore_when_parent_deleted_tech_process_versions
-- Что делает:
-- - BEFORE UPDATE OF is_deleted, deleted_at на tech_process_versions
--   запрещает restore (is_deleted=false), если родитель tech_process_catalog помечен is_deleted=true.
CREATE OR REPLACE FUNCTION public.prevent_restore_when_parent_deleted_tech_process_versions()
RETURNS TRIGGER
LANGUAGE plpgsql
AS $$
BEGIN
  IF NEW.is_deleted = false AND (OLD.is_deleted = true OR OLD.deleted_at IS NOT NULL) THEN
    IF EXISTS (
      SELECT 1 FROM public.tech_process_catalog t
      WHERE t.global_id = NEW.techc_process_id AND t.is_deleted = true
    ) THEN
      RAISE EXCEPTION 'Cannot restore tech_process_versions: parent tech_process_catalog(global_id=%) is soft-deleted. Restore parent first.', NEW.techc_process_id;
    END IF;
  END IF;
  RETURN NEW;
END;
$$;

DROP TRIGGER IF EXISTS trg_prevent_restore_when_parent_deleted_tech_process_versions ON public.tech_process_versions;

CREATE TRIGGER trg_prevent_restore_when_parent_deleted_tech_process_versions
BEFORE UPDATE OF is_deleted, deleted_at ON public.tech_process_versions
FOR EACH ROW
EXECUTE FUNCTION public.prevent_restore_when_parent_deleted_tech_process_versions();
